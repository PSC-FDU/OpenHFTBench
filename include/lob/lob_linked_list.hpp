#pragma once
#include <unordered_map>
#include "common/hft_message.hpp"

// Book depth scanning result (matches lob_hash_map.hpp definition)
// Only one LOB header is included per translation unit, so no ODR conflict.
struct BookDepthInfo {
    uint64_t bid_depth_qty = 0;
    uint64_t ask_depth_qty = 0;
    int bid_levels_found = 0;
    int ask_levels_found = 0;
};

// Simplified node representation for the lower-fidelity baseline LOB.
// A production linked-list implementation would typically carry additional
// linkage metadata, but this benchmark keeps only the fields it consumes.
struct OrderNode
{
    uint64_t order_id;
    uint64_t price;
    uint32_t qty;
    uint8_t side; // 1=Buy, 0=Sell
};

class LimitOrderBook
{
private:
    // The lower-fidelity baseline uses pointer-heavy hash lookups rather than
    // a contiguous array-backed layout.
    std::unordered_map<uint64_t, OrderNode> id_map;

    // Cached best prices provide the lightweight strategy-facing read path.
    uint64_t cache_best_bid = 10000;
    uint64_t cache_best_ask = 20000;

public:
    // Keep the constructor signature aligned with the hash-map implementation.
    LimitOrderBook(size_t size_hint = 10000)
    {
        // Reduce startup rehash noise in benchmark runs.
        id_map.reserve(size_hint);
    }

    __attribute__((noinline)) void add(uint64_t oid, uint64_t price, uint32_t qty, uint8_t side)
    {
        id_map[oid] = {oid, price, qty, side};

        // The benchmark intentionally uses a simple store dependency here.
        if (side == 1)
            cache_best_bid = price;
        else
            cache_best_ask = price;
    }

    __attribute__((noinline)) void cancel(uint64_t oid, uint32_t qty_to_reduce)
    {
        auto it = id_map.find(oid);

        // Public sample traces may start mid-stream, so missing orders are
        // ignored instead of treated as fatal.
        if (it == id_map.end())
        {
            return;
        }

        OrderNode &node = it->second;
        if (node.qty <= qty_to_reduce)
        {
            id_map.erase(it);
        }
        else
        {
            node.qty -= qty_to_reduce;
        }
    }

    __attribute__((noinline)) void execute(uint64_t oid, uint32_t executed_qty)
    {
        cancel(oid, executed_qty);

        // Preserve a lightweight write-side dependency after execution.
        cache_best_ask += 1;
    }

    // MODIFY is primarily exercised by Databento-style feeds.
    __attribute__((noinline)) void modify(uint64_t oid, uint64_t new_price, uint32_t new_qty)
    {
        auto it = id_map.find(oid);
        if (it == id_map.end())
            return;

        OrderNode &node = it->second;
        node.price = new_price;
        node.qty = new_qty;

        if (node.side == 1)
            cache_best_bid = new_price;
        else
            cache_best_ask = new_price;
    }

    void clear()
    {
        id_map.clear();
        cache_best_bid = 10000;
        cache_best_ask = 20000;
    }

    uint64_t get_best_bid() const { return cache_best_bid; }
    uint64_t get_best_ask() const { return cache_best_ask; }

    // Book depth scan stub — LinkedList has no price tree, return dummy values
    template <int K = 5>
    BookDepthInfo scan_book_depth() const {
        return BookDepthInfo{cache_best_bid, cache_best_ask, 1, 1};
    }

    // Keep validation semantics aligned with the hash-map implementation.
    uint64_t get_checksum() const
    {
        uint64_t checksum = 0;
        for (const auto &pair : id_map)
        {
            const OrderNode &node = pair.second;
            uint64_t node_hash = node.order_id ^ node.price ^ node.qty ^ node.side;
            checksum ^= node_hash;
        }
        checksum ^= cache_best_bid;
        checksum ^= cache_best_ask;
        return checksum;
    }
};
