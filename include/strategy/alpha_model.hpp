#pragma once

#include <immintrin.h>
#include "common/hft_message.hpp"
#include "strategy/strategy_state.hpp"

// =========================================================
// Alpha Calculation Module (Compute Bound)
// =========================================================
// Simple linear prediction model: Signal = sum(weight_i * price_i)
// Uses SSE 128-bit (not AVX, to avoid gem5 vextractf128 issues).

__attribute__((always_inline))
inline bool simulate_alpha_calculation(const HftMessage& msg, StrategyState& state)
{
    // Update sliding window (ring buffer, 8 elements)
    state.history_price[state.history_idx] = static_cast<float>(msg.price);
    state.history_idx = (state.history_idx + 1) & 7;

    // Weights: [0.1, 0.2, 0.3, 0.4, 0.4, 0.3, 0.2, 0.1]
    __m128 w_lo = _mm_set_ps(0.4f, 0.3f, 0.2f, 0.1f);
    __m128 w_hi = _mm_set_ps(0.1f, 0.2f, 0.3f, 0.4f);

    __m128 p_lo = _mm_loadu_ps(&state.history_price[0]);
    __m128 p_hi = _mm_loadu_ps(&state.history_price[4]);

    __m128 sum = _mm_add_ps(_mm_mul_ps(p_lo, w_lo), _mm_mul_ps(p_hi, w_hi));
    sum = _mm_hadd_ps(sum, sum);
    sum = _mm_hadd_ps(sum, sum);

    return _mm_cvtss_f32(sum) > 1.0f;
}
