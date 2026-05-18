#pragma once

#include <thread>
#include <iostream>
#include <vector>

#include "common/hft_message.hpp"
#include "common/compiler_barriers.hpp"
#include "common/validation.hpp"
#include "gem5/gem5_ops.hpp"
#include "strategy/strategy_state.hpp"
#include "strategy/strategy_dispatch.hpp"

// =========================================================
// Addressing Policies
// =========================================================

constexpr size_t RING_BUFFER_SIZE = 131072; // 4MB window (131072 × 32B)
constexpr size_t RING_BUFFER_MASK = RING_BUFFER_SIZE - 1;
static_assert((RING_BUFFER_SIZE & RING_BUFFER_MASK) == 0, "Must be power of two");

struct LinearAddressing {
    static constexpr const char* name = "Linear (Full Dataset Traversal)";
    static constexpr bool is_ring = false;
    static inline size_t get_index(size_t head) { return head; }
};

struct RingAddressing {
    static constexpr const char* name = "Ring (4MB Window)";
    static constexpr bool is_ring = true;
    static inline size_t get_index(size_t head) { return head & RING_BUFFER_MASK; }
};

// =========================================================
// Checksum accumulator (used by native validation)
// =========================================================
inline void accumulate_checksum(uint64_t& checksum, const StrategyState& s)
{
    checksum = (checksum << 1) | (checksum >> 63);
    checksum ^= static_cast<uint64_t>(s.pnl);
    checksum ^= static_cast<uint64_t>(s.position);
    checksum ^= s.order_count;
}

// =========================================================
// Runner: Single Thread
// =========================================================
template <typename AddressingPolicy>
void run_single_thread(const std::vector<HftMessage>& g_data,
                       std::vector<HftMessage>& g_buffer,
                       uint64_t total_ops)
{
    std::cout << "[Info] Mode: Single Thread" << std::endl;

    // Warmup
    {
        StrategyState warmup_state;
        for (size_t i = 0; i < std::min<size_t>(10000, g_buffer.size()); ++i)
            process_dispatch(g_buffer[i], warmup_state);
        DoNotOptimize(warmup_state.pnl);
        ClobberMemory();
    }

    m5_reset_stats();

    StrategyState state;
    uint64_t checksum = 0;
    uint64_t iterations = std::max<uint64_t>(1, total_ops / g_data.size());

    for (uint64_t iter = 0; iter < iterations; ++iter) {
        for (size_t i = 0; i < g_data.size(); ++i) {
            const HftMessage* msg;
            if constexpr (AddressingPolicy::is_ring) {
                size_t idx = AddressingPolicy::get_index(i);
                copy_hft_message(g_buffer[idx], g_data[i]);
                msg = &g_buffer[idx];
            } else {
                msg = &g_buffer[i];
            }
            process_dispatch(*msg, state);
#ifdef ENABLE_VALIDATION
            accumulate_checksum(checksum, state);
#endif
        }
    }

    DoNotOptimize(state.pnl);
    DoNotOptimize(state.position);
    ClobberMemory();
    m5_dump_stats();

#ifdef ENABLE_VALIDATION
    hft_benchmark::print_strategy_validation(checksum, state);
#endif
}

// =========================================================
// Runner: Multi-thread DMA (Producer-Consumer)
// =========================================================
template <typename AddressingPolicy>
void run_dma_multithread(const std::vector<HftMessage>& g_data,
                         std::vector<HftMessage>& g_buffer,
                         SharedState& g_state,
                         uint64_t total_ops)
{
    std::cout << "[Info] Mode: Multi-thread DMA (Producer-Consumer)" << std::endl;

    std::thread producer([&g_data, &g_buffer, &g_state, total_ops]() {
        size_t local_head = 0;
        for (uint64_t i = 0; i < total_ops; ++i) {
            size_t read_pos = g_state.read_head.load(std::memory_order_relaxed);
            while (local_head - read_pos >= g_buffer.size()) {
                std::this_thread::yield();
                read_pos = g_state.read_head.load(std::memory_order_relaxed);
            }
            size_t idx = AddressingPolicy::get_index(local_head);
            if (!AddressingPolicy::is_ring && idx >= g_buffer.size())
                idx = idx % g_buffer.size();
            copy_hft_message(g_buffer[idx], g_data[i % g_data.size()]);
            local_head++;
            g_state.write_head.store(local_head, std::memory_order_release);
        }
        g_state.producer_done.store(true, std::memory_order_release);
    });

    std::thread consumer([&g_buffer, &g_state]() {
        StrategyState state;
        size_t local_head = 0;
        uint64_t checksum = 0;

        m5_reset_stats();

        while (true) {
            size_t write_pos = g_state.write_head.load(std::memory_order_acquire);
            if (local_head == write_pos) {
                if (g_state.producer_done.load(std::memory_order_acquire)) break;
                std::this_thread::yield();
                continue;
            }
            while (local_head < write_pos) {
                size_t idx = AddressingPolicy::get_index(local_head);
                if (!AddressingPolicy::is_ring && idx >= g_buffer.size())
                    idx = idx % g_buffer.size();
                process_dispatch(g_buffer[idx], state);
#ifdef ENABLE_VALIDATION
                accumulate_checksum(checksum, state);
#endif
                local_head++;
            }
            g_state.read_head.store(local_head, std::memory_order_release);
        }

        DoNotOptimize(state.pnl);
        ClobberMemory();
        m5_dump_stats();

#ifdef ENABLE_VALIDATION
        hft_benchmark::print_strategy_validation(checksum, state);
#endif
    });

    producer.join();
    consumer.join();
}
