#pragma once

#include <cstdint>
#include <atomic>

// =========================================================
// Strategy State
// =========================================================

// Mock MMIO area for doorbell IO simulation (64-byte aligned)
struct alignas(64) MMIO_Area
{
    uint64_t command_reg;
    uint64_t data_reg[7];
};
inline MMIO_Area g_mock_mmio;

// Strategy execution context
struct StrategyState
{
    int64_t  position      = 0;
    int64_t  max_pos_limit = 100;
    int64_t  pnl           = 0;
    uint64_t order_count   = 0;
    uint64_t risk_trigger  = 0;

    // Alpha calculation state (8-element sliding window)
    float history_price[8] = {0.0f};
    int   history_idx      = 0;
};

// =========================================================
// Multi-thread Shared State (DMA mode)
// =========================================================

struct alignas(64) SharedState
{
    std::atomic<size_t> write_head{0};
    char pad1[56];
    std::atomic<size_t> read_head{0};
    char pad2[56];
    std::atomic<bool> producer_done{false};
};
