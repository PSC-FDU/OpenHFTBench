#pragma once

#include <cstdint>
#include <cstring>

// =========================================================
// HFT Message Types
// =========================================================
// Maps raw events from different data sources (LOBSTER, Databento, IEX)
// to a unified set of operations for the LOB engine.
//
// | MsgType     | LOBSTER     | Databento MBO | IEX DEEP      |
// |:------------|:------------|:--------------|:--------------|
// | MSG_ADD     | 1           | 'A'           | 'a' (0x61)    |
// | MSG_CANCEL  | 2, 3        | 'C'           | 'R' (0x52)    |
// | MSG_EXECUTE | 4, 5        | 'T', 'F'      | 'L' (0x4C)    |
// | MSG_MODIFY  | N/A         | 'M'           | 'M' (0x4D)    |
// | MSG_CLEAR   | N/A         | 'R'           | 'C' (0x43)    |
// | MSG_HALT    | 7           | (Status Flag) | 'H', 'O', 'P' |
// | MSG_OTHER   | Others      | 'N', Others   | 'T', 'S', ... |

enum MsgType : uint8_t
{
    MSG_ADD     = 1,  // Insert new limit order
    MSG_CANCEL  = 2,  // Cancel (partial or full)
    MSG_EXECUTE = 3,  // Execution / fill
    MSG_MODIFY  = 4,  // In-place modify (price/qty)
    MSG_CLEAR   = 5,  // Clear entire book (rare, cache-polluting)
    MSG_HALT    = 6,  // Trading halt / circuit breaker
    MSG_OTHER   = 0   // Noise / skip
};

// =========================================================
// HFT Message Structure (32 bytes, cache-line aligned)
// =========================================================
// Matches the binary format produced by utils/sample_parser/*.py
struct alignas(32) __attribute__((packed)) HftMessage
{
    uint64_t timestamp; // 8B: nanosecond timestamp
    uint64_t order_id;  // 8B: unique order ID (primary key)
    uint64_t price;     // 8B: fixed-point price (real × 10000)
    uint32_t qty;       // 4B: quantity
    uint8_t  type;      // 1B: MsgType
    uint8_t  side;      // 1B: 1=Buy, 0=Sell
    uint8_t  pad[2];    // 2B: alignment padding
};
static_assert(sizeof(HftMessage) == 32, "HftMessage must be 32 bytes");

// Manual 8-byte-wide copy to avoid packed-struct alignment issues in gem5.
// memcpy and direct assignment may generate unaligned accesses that gem5 rejects.
inline void copy_hft_message(HftMessage& dst, const HftMessage& src) {
    const uint64_t* s = reinterpret_cast<const uint64_t*>(&src);
    uint64_t*       d = reinterpret_cast<uint64_t*>(&dst);
    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
}
