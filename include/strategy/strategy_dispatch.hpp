#pragma once

#include "common/hft_message.hpp"
#include "strategy/strategy_state.hpp"
#include "strategy/alpha_model.hpp"
#include "strategy/doorbell_io.hpp"

// =========================================================
// Strategy Dispatch (single shared definition)
// =========================================================
// The core event-driven trading logic. Handles all MsgType cases.
// Alpha calculation and Doorbell IO are conditionally compiled via macros:
//   -DENABLE_ALPHA_CALC   → activates SSE alpha model
//   -DENABLE_DOORBELL_IO  → activates MOVNTI doorbell simulation

__attribute__((always_inline))
inline void process_dispatch(const HftMessage& msg, StrategyState& state)
{
    switch (msg.type) {
    case MSG_ADD: {
        bool alpha_signal = true;
#ifdef ENABLE_ALPHA_CALC
        alpha_signal = simulate_alpha_calculation(msg, state);
#endif
        if (alpha_signal) {
            if (msg.side == 1) {
                if (state.position + msg.qty > state.max_pos_limit) {
                    state.risk_trigger++;
                    return;
                }
#ifdef ENABLE_DOORBELL_IO
                simulate_doorbell_io(msg.order_id, msg.price);
#endif
                state.position += msg.qty;
            } else {
                if (state.position - msg.qty < -state.max_pos_limit) {
                    state.risk_trigger++;
                    return;
                }
#ifdef ENABLE_DOORBELL_IO
                simulate_doorbell_io(msg.order_id, msg.price);
#endif
                state.position -= msg.qty;
            }
            state.order_count++;
        }
        break;
    }
    case MSG_CANCEL:
        if (msg.qty > 500) state.risk_trigger++;
        break;
    case MSG_EXECUTE:
        state.pnl += (msg.side == 1 ? -1 : 1) * (int64_t)msg.price * msg.qty;
        break;
    case MSG_MODIFY:
        if ((msg.order_id & 1) == 0) state.order_count++;
        break;
    case MSG_CLEAR:
        state.position = 0;
        state.risk_trigger = 0;
        break;
    case MSG_HALT:
        state.max_pos_limit = 0;
        break;
    default:
        break;
    }
}
