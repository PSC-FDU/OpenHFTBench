#pragma once

#include <iostream>
#include <iomanip>
#include <cstdint>

#include "strategy/strategy_state.hpp"

namespace hft_benchmark {

// =========================================================
// Validation Output (Native Mode Only)
// =========================================================
// Prints deterministic state for cross-variant consistency checks.
// Guarded by #ifdef ENABLE_VALIDATION at call sites.

inline void print_strategy_validation(uint64_t checksum, const StrategyState& s)
{
    std::cout << "\n[Validation] --------------------------------" << std::endl;
    std::cout << "[Validation] Global Checksum:  0x" << std::hex << checksum << std::dec << std::endl;
    std::cout << "[Validation] Final PNL:        " << s.pnl << std::endl;
    std::cout << "[Validation] Final Position:   " << s.position << std::endl;
    std::cout << "[Validation] Total Orders:     " << s.order_count << std::endl;
    std::cout << "[Validation] Risk Triggers:    " << s.risk_trigger << std::endl;
    std::cout << "[Validation] --------------------------------" << std::endl;
}

template <typename LOB>
inline void print_pipeline_validation(uint64_t checksum, const StrategyState& s, const LOB& lob)
{
    std::cout << "\n[Validation] --------------------------------" << std::endl;
    std::cout << "[Validation] Global Checksum:  0x" << std::hex << checksum << std::dec << std::endl;
    std::cout << "[Validation] LOB Checksum:     0x" << std::hex << lob.get_checksum() << std::dec << std::endl;
    std::cout << "[Validation] Final PNL:        " << s.pnl << std::endl;
    std::cout << "[Validation] Final Position:   " << s.position << std::endl;
    std::cout << "[Validation] Total Orders:     " << s.order_count << std::endl;
    std::cout << "[Validation] Risk Triggers:    " << s.risk_trigger << std::endl;
    std::cout << "[Validation] Best Bid:         " << lob.get_best_bid() << std::endl;
    std::cout << "[Validation] Best Ask:         " << lob.get_best_ask() << std::endl;
    std::cout << "[Validation] --------------------------------" << std::endl;
}

template <typename LOB>
inline void print_lob_validation(uint64_t total_msgs, const LOB& lob)
{
    std::cout << "\n[Validation] --------------------------------" << std::endl;
    std::cout << "[Validation] Messages Processed: " << total_msgs << std::endl;
    std::cout << "[Validation] LOB Checksum:       0x" << std::hex << lob.get_checksum() << std::dec << std::endl;
    std::cout << "[Validation] Final Best Bid:     " << lob.get_best_bid() << std::endl;
    std::cout << "[Validation] Final Best Ask:     " << lob.get_best_ask() << std::endl;
    std::cout << "[Validation] --------------------------------" << std::endl;
}

} // namespace hft_benchmark
