#pragma once

#include <immintrin.h>
#include "strategy/strategy_state.hpp"

// =========================================================
// Doorbell / Bus Write Simulation (IO Bound)
// =========================================================
// Simulates sending an order to FPGA/NIC hardware:
//   - Non-temporal stores (MOVNTI) bypass cache
//   - SFENCE ensures write ordering
// This is a key latency bottleneck in real HFT order submission.

__attribute__((always_inline))
inline void simulate_doorbell_io(uint64_t order_id, uint64_t price)
{
    _mm_stream_si64(reinterpret_cast<long long*>(&g_mock_mmio.data_reg[0]), order_id);
    _mm_stream_si64(reinterpret_cast<long long*>(&g_mock_mmio.data_reg[1]), price);
    _mm_stream_si64(reinterpret_cast<long long*>(&g_mock_mmio.command_reg), 1);
    _mm_sfence();
}
