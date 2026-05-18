#pragma once

#include "common/hft_message.hpp"

// =========================================================
// Unified LOB Dispatch
// =========================================================
// Single definition of the LOB message dispatch switch,
// shared by all LOB, pipeline, and benchmark entry points.

template <typename LOB>
__attribute__((always_inline))
inline void dispatch_lob(const HftMessage& msg, LOB& lob)
{
    switch (msg.type) {
    case MSG_ADD:     lob.add(msg.order_id, msg.price, msg.qty, msg.side); break;
    case MSG_CANCEL:  lob.cancel(msg.order_id, msg.qty);                   break;
    case MSG_EXECUTE: lob.execute(msg.order_id, msg.qty);                  break;
    case MSG_MODIFY:  lob.modify(msg.order_id, msg.price, msg.qty);        break;
    case MSG_CLEAR:   lob.clear();                                         break;
    default:          break; // MSG_HALT, MSG_OTHER: no LOB action
    }
}

// Phase profiling variant: hash probe only, tree updates deferred
template <typename LOB>
__attribute__((always_inline))
inline void dispatch_lob_hash_only(const HftMessage& msg, LOB& lob)
{
    switch (msg.type) {
    case MSG_ADD:     lob.template add<true>(msg.order_id, msg.price, msg.qty, msg.side); break;
    case MSG_CANCEL:  lob.template cancel<true>(msg.order_id, msg.qty);                   break;
    case MSG_EXECUTE: lob.template execute<true>(msg.order_id, msg.qty);                  break;
    case MSG_MODIFY:  lob.template modify<true>(msg.order_id, msg.price, msg.qty);        break;
    case MSG_CLEAR:   lob.clear(); break;
    default:          break;
    }
}
