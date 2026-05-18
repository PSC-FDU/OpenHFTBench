#pragma once

#include <thread>
#include <iostream>
#include <vector>

#include "common/hft_message.hpp"
#include "common/compiler_barriers.hpp"
#include "common/validation.hpp"
#include "gem5/gem5_ops.hpp"
#include "lob/lob_dispatch.hpp"
#include "lob/lob_config.hpp"
#include "strategy/strategy_dispatch.hpp"
#include "strategy/strategy_runners.hpp"  // AddressingPolicy, SharedState, checksum
#include "pipeline/per_event_profiler.hpp"

// --- LOB Implementation Selection ---
#ifdef LOB_IMPL_LINKED_LIST
#include "lob/lob_linked_list.hpp"
#define PIPELINE_LOB_IMPL_NAME "LinkedList (Baseline)"
#else
#include "lob/lob_hash_map.hpp"
#define PIPELINE_LOB_IMPL_NAME "HashMap (Optimized)"
#endif

// =========================================================
// Pipeline: Full Processing Step (4-stage)
// =========================================================
// Stage 1: LOB Update        (Memory Bound)
// Stage 2: Read BBO           (Store-to-Load / RAW Dependency)
// Stage 3: Strategy Dispatch  (Branch + Compute)
// Stage 4: Decision Integration (Data Dependency Chain)

__attribute__((always_inline))
inline void pipeline_process(const HftMessage& msg, LimitOrderBook& lob, StrategyState& state)
{
    hft_benchmark::global_profiler.begin_event(msg.type);

#ifdef PHASE_PROFILING
    // Phase 1: Hash probe only (tree updates deferred)
    dispatch_lob_hash_only(msg, lob);

    // Mid-event stat snapshot (hash → tree boundary)
    hft_benchmark::global_profiler.mid_event();

    // Phase 2: Tree operations
    lob.flush_deferred_updates();
    uint64_t bid = lob.get_best_bid();
    uint64_t ask = lob.get_best_ask();
  #ifdef ENABLE_BOOK_SCANNING
    auto depth = lob.scan_book_depth<BOOK_SCAN_DEPTH>();
  #endif
#else
    // Original: hash + tree together
    dispatch_lob(msg, lob);
    uint64_t bid = lob.get_best_bid();
    uint64_t ask = lob.get_best_ask();
  #ifdef ENABLE_BOOK_SCANNING
    auto depth = lob.scan_book_depth<BOOK_SCAN_DEPTH>();
  #endif
#endif

    hft_benchmark::global_profiler.end_event();

    // Strategy (outside profiling — compute-bound, no cache miss)
    process_dispatch(msg, state);

    uint64_t mid = (bid + ask) >> 1;
    int64_t spread = ask - bid;
    if (spread > 0 && mid > 0) {
        DoNotOptimize(mid);
        DoNotOptimize(state.pnl);
#ifdef ENABLE_BOOK_SCANNING
        // Consume scanning result — compute book imbalance
        int64_t imbalance = static_cast<int64_t>(depth.bid_depth_qty)
                          - static_cast<int64_t>(depth.ask_depth_qty);
        DoNotOptimize(imbalance);
#endif
    }
}


// =========================================================
// Pipeline checksum (includes LOB state)
// =========================================================
inline void accumulate_pipeline_checksum(uint64_t& checksum,
                                         const StrategyState& s,
                                         const LimitOrderBook& lob)
{
    accumulate_checksum(checksum, s);
    checksum ^= lob.get_best_bid() ^ lob.get_best_ask();
}

// =========================================================
// Runner: Single Thread Pipeline
// =========================================================
template <typename AddressingPolicy>
void run_pipeline_single_thread(const std::vector<HftMessage>& g_data,
                                std::vector<HftMessage>& g_buffer,
                                uint64_t total_ops)
{
    std::cout << "[Pipeline] Mode: Single Thread" << std::endl;
    std::cout << "[Pipeline] LOB:  " << PIPELINE_LOB_IMPL_NAME << std::endl;

    // Warmup
    {
        LimitOrderBook warmup_lob(131072);
        StrategyState warmup_state;
        for (size_t i = 0; i < std::min<size_t>(10000, g_buffer.size()); ++i)
            pipeline_process(g_buffer[i], warmup_lob, warmup_state);
        DoNotOptimize(warmup_state.pnl);
        DoNotOptimize(warmup_lob.get_best_bid());
        ClobberMemory();
    }

    m5_reset_stats();

    LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);
    StrategyState state;
    uint64_t checksum = 0;
    uint64_t iterations = std::max<uint64_t>(1, total_ops / g_data.size());

    for (uint64_t iter = 0; iter < iterations; ++iter) {
        if (iter > 0) lob.clear();

        for (size_t i = 0; i < g_data.size(); ++i) {
            const HftMessage* msg;
            if constexpr (AddressingPolicy::is_ring) {
                size_t idx = AddressingPolicy::get_index(i);
                copy_hft_message(g_buffer[idx], g_data[i]);
                msg = &g_buffer[idx];
            } else {
                msg = &g_buffer[i];
            }
            pipeline_process(*msg, lob, state);
#ifdef ENABLE_VALIDATION
            accumulate_pipeline_checksum(checksum, state, lob);
#endif
        }
    }

    DoNotOptimize(state.pnl);
    DoNotOptimize(state.position);
    DoNotOptimize(lob.get_best_bid());
    ClobberMemory();
    m5_dump_stats();

#ifdef ENABLE_VALIDATION
    hft_benchmark::print_pipeline_validation(checksum, state, lob);
#endif
}

// =========================================================
// Runner: DMA Multi-thread Pipeline
// =========================================================
template <typename AddressingPolicy>
void run_pipeline_dma_multithread(const std::vector<HftMessage>& g_data,
                                  std::vector<HftMessage>& g_buffer,
                                  SharedState& g_state,
                                  uint64_t total_ops)
{
    std::cout << "[Pipeline] Mode: Multi-thread DMA (Producer-Consumer)" << std::endl;
    std::cout << "[Pipeline] LOB:  " << PIPELINE_LOB_IMPL_NAME << std::endl;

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
        LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);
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
                pipeline_process(g_buffer[idx], lob, state);
#ifdef ENABLE_VALIDATION
                accumulate_pipeline_checksum(checksum, state, lob);
#endif
                local_head++;
            }
            g_state.read_head.store(local_head, std::memory_order_release);
        }

        DoNotOptimize(state.pnl);
        DoNotOptimize(lob.get_best_bid());
        ClobberMemory();
        m5_dump_stats();

#ifdef ENABLE_VALIDATION
        hft_benchmark::print_pipeline_validation(checksum, state, lob);
#endif
    });

    producer.join();
    consumer.join();
}
