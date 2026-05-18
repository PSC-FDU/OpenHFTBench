#pragma once
#include <vector>
#include <list>
#include <map>
#include <iostream>
#include <cstring>
#include "common/hft_message.hpp"

// Book depth scanning result (used by both HashMap and LinkedList LOB impls)
struct BookDepthInfo {
    uint64_t bid_depth_qty = 0;  // Sum qty of top-K bid levels
    uint64_t ask_depth_qty = 0;  // Sum qty of top-K ask levels
    int bid_levels_found = 0;
    int ask_levels_found = 0;
};

// Per-order entry within a price level queue.
// std::list nodes are heap-allocated -> pointer-chasing on traversal.
struct QueueNode {
    uint64_t order_id;
    uint32_t qty;
};

// Aggregated price level + FIFO order queue.
struct PriceLevel {
    uint32_t total_qty = 0;
    std::list<QueueNode> orders;
};

// Phase profiling: deferred tree update descriptor
struct DeferredTreeUpdate {
    uint64_t price;
    uint64_t order_id;
    uint8_t side;
    int32_t qty_delta;
};

using QueueIter = std::list<QueueNode>::iterator;

// Order node stored in the open-addressing hash table.
// Fast path stores direct links into the price-level structure.
// This removes:
// 1. O(K) queue scan on cancel/execute
// 2. O(log P) tree.find(price) on partial updates
struct OrderNode
{
    uint64_t order_id = 0;
    uint64_t price = 0;
    uint32_t qty = 0;
    uint8_t side = 0;     // 1=Buy, 0=Sell
    bool valid = false;   // slot in hash table is occupied
    bool has_fast_link = false;

    // Stable as long as the price level itself is not erased.
    PriceLevel* level_ptr = nullptr;

    // Valid only when has_fast_link == true.
    QueueIter queue_iter{};
};

class LimitOrderBook
{
private:
    // Core data structure: open-addressing hash table (linear probing)
    std::vector<OrderNode> table;
    size_t capacity;
    size_t mask;

    // Price level trees (std::map => red-black tree)
    std::map<uint64_t, PriceLevel> bid_levels; // BBO = rbegin()
    std::map<uint64_t, PriceLevel> ask_levels; // BBO = begin()

    // Phase profiling: deferred tree update queue
    std::vector<DeferredTreeUpdate> deferred_updates_;

    inline std::map<uint64_t, PriceLevel>& treeForSide(uint8_t side)
    {
        return (side == 1) ? bid_levels : ask_levels;
    }

    inline const std::map<uint64_t, PriceLevel>& treeForSide(uint8_t side) const
    {
        return (side == 1) ? bid_levels : ask_levels;
    }

    inline void clearFastLink(OrderNode& node)
    {
        node.level_ptr = nullptr;
        node.has_fast_link = false;
    }

    // Slow path used only by:
    // 1. phase-profiling deferred updates
    // 2. rare fallback when a fast link is unavailable
    inline void update_price_level_slow(uint64_t price, uint8_t side,
                                        uint64_t order_id, int32_t qty_delta)
    {
        auto& tree = treeForSide(side);

        if (qty_delta > 0) {
            auto& level = tree[price];
            level.total_qty += static_cast<uint32_t>(qty_delta);
            level.orders.push_back({order_id, static_cast<uint32_t>(qty_delta)});
            return;
        }

        auto it = tree.find(price);
        if (it == tree.end())
            return;

        auto& level = it->second;
        uint32_t reduce = static_cast<uint32_t>(-qty_delta);

        // Fallback O(K) scan. Kept for deferred/phase-profiling path.
        for (auto qit = level.orders.begin(); qit != level.orders.end(); ++qit) {
            if (qit->order_id == order_id) {
                if (qit->qty <= reduce) {
                    level.orders.erase(qit);
                } else {
                    qit->qty -= reduce;
                }
                break;
            }
        }

        if (level.total_qty <= reduce) {
            tree.erase(it);
        } else {
            level.total_qty -= reduce;
        }
    }

    // Fast path: add an order into the corresponding price level and
    // store direct links back into the hash-table node.
    inline void add_to_level(OrderNode& node, uint64_t price, uint8_t side,
                             uint64_t order_id, uint32_t qty)
    {
        auto& tree = treeForSide(side);
        auto level_it = tree.emplace(price, PriceLevel{}).first;
        auto& level = level_it->second;

        level.total_qty += qty;
        level.orders.push_back({order_id, qty});

        auto qit = level.orders.end();
        --qit;

        node.level_ptr = &level;
        node.queue_iter = qit;
        node.has_fast_link = true;
    }

    // Fast path: remove the whole order from its price level.
    // If the price level becomes empty, erase it from the tree by key.
    inline void remove_from_level(OrderNode& node, uint32_t reduce)
    {
        if (!node.has_fast_link || node.level_ptr == nullptr) {
            update_price_level_slow(node.price, node.side, node.order_id,
                                    -static_cast<int32_t>(reduce));
            clearFastLink(node);
            return;
        }

        PriceLevel* level = node.level_ptr;
        level->orders.erase(node.queue_iter);

        if (level->total_qty <= reduce) {
            auto& tree = treeForSide(node.side);
            tree.erase(node.price); // Only happens when a level becomes empty.
        } else {
            level->total_qty -= reduce;
        }

        clearFastLink(node);
    }

    // Fast path: partial cancel/execute.
    inline void reduce_qty_in_level(OrderNode& node, uint32_t reduce)
    {
        if (!node.has_fast_link || node.level_ptr == nullptr) {
            update_price_level_slow(node.price, node.side, node.order_id,
                                    -static_cast<int32_t>(reduce));
            return;
        }

        node.level_ptr->total_qty -= reduce;
        node.queue_iter->qty -= reduce;
    }

public:
    LimitOrderBook(size_t size_hint = 131072)
    {
        capacity = 1;
        while (capacity < size_hint)
            capacity <<= 1;
        mask = capacity - 1;

        table.resize(capacity);
        for (auto& node : table) {
            node.valid = false;
            node.has_fast_link = false;
            node.level_ptr = nullptr;
        }

        deferred_updates_.reserve(4);
    }

    // --- Phase Profiling: Deferred Tree Update API ---
    void defer_tree_update(uint64_t price, uint8_t side,
                           uint64_t order_id, int32_t qty_delta)
    {
        deferred_updates_.push_back({price, order_id, side, qty_delta});
    }

    void flush_deferred_updates()
    {
        for (auto& u : deferred_updates_)
            update_price_level_slow(u.price, u.side, u.order_id, u.qty_delta);
        deferred_updates_.clear();
    }

    // --- Book Depth Scanning ---
    template <int K = 5>
    __attribute__((noinline))
    BookDepthInfo scan_book_depth() const
    {
        BookDepthInfo info{};

        {
            auto it = bid_levels.rbegin();
            for (int i = 0; i < K && it != bid_levels.rend(); ++i, ++it) {
                for (const auto& order : it->second.orders) {
                    info.bid_depth_qty += order.qty;
                }
                info.bid_levels_found++;
            }
        }

        {
            auto it = ask_levels.begin();
            for (int i = 0; i < K && it != ask_levels.end(); ++i, ++it) {
                for (const auto& order : it->second.orders) {
                    info.ask_depth_qty += order.qty;
                }
                info.ask_levels_found++;
            }
        }

        return info;
    }

    inline size_t hash(uint64_t oid) const
    {
        return (oid * 2654435761u) & mask;
    }

    // [ADD]
    // Defer=true: hash-only pass for phase profiling
    template <bool Defer = false>
    __attribute__((always_inline))
    void add(uint64_t oid, uint64_t price, uint32_t qty, uint8_t side)
    {
        size_t idx = hash(oid);
        size_t start_idx = idx;

        while (true)
        {
            // Empty slot -> insert new order
            if (!table[idx].valid)
            {
                table[idx].order_id = oid;
                table[idx].price = price;
                table[idx].qty = qty;
                table[idx].side = side;
                table[idx].valid = true;

                if constexpr (Defer) {
                    defer_tree_update(price, side, oid,
                                      +static_cast<int32_t>(qty));
                    clearFastLink(table[idx]);
                } else {
                    add_to_level(table[idx], price, side, oid, qty);
                }
                break;
            }

            // Same order_id -> overwrite existing order
            if (table[idx].order_id == oid)
            {
                if (table[idx].qty > 0) {
                    if constexpr (Defer) {
                        defer_tree_update(table[idx].price, table[idx].side, oid,
                                          -static_cast<int32_t>(table[idx].qty));
                    } else {
                        remove_from_level(table[idx], table[idx].qty);
                    }
                }

                table[idx].order_id = oid;
                table[idx].price = price;
                table[idx].qty = qty;
                table[idx].side = side;
                table[idx].valid = true;

                if constexpr (Defer) {
                    defer_tree_update(price, side, oid,
                                      +static_cast<int32_t>(qty));
                    clearFastLink(table[idx]);
                } else {
                    add_to_level(table[idx], price, side, oid, qty);
                }
                break;
            }

            idx = (idx + 1) & mask;
            if (idx == start_idx)
                return; // table full
        }
    }

    // [CANCEL]
    // Normal path: hash probe + direct iterator-based update/removal
    // Defer path: hash probe + deferred queue
    template <bool Defer = false>
    __attribute__((always_inline))
    void cancel(uint64_t oid, uint32_t qty_to_reduce)
    {
        size_t idx = hash(oid);
        size_t start_idx = idx;

        while (true)
        {
            if (!table[idx].valid)
                return;

            if (table[idx].order_id == oid)
            {
                if (table[idx].qty == 0)
                    return; // tombstone

                if (table[idx].qty <= qty_to_reduce)
                {
                    if constexpr (Defer) {
                        defer_tree_update(table[idx].price, table[idx].side, oid,
                                          -static_cast<int32_t>(table[idx].qty));
                    } else {
                        remove_from_level(table[idx], table[idx].qty);
                    }

                    table[idx].qty = 0;
                    clearFastLink(table[idx]);
                }
                else
                {
                    if constexpr (Defer) {
                        defer_tree_update(table[idx].price, table[idx].side, oid,
                                          -static_cast<int32_t>(qty_to_reduce));
                    } else {
                        reduce_qty_in_level(table[idx], qty_to_reduce);
                    }

                    table[idx].qty -= qty_to_reduce;
                }
                return;
            }

            idx = (idx + 1) & mask;
            if (idx == start_idx)
                return;
        }
    }

    // [EXECUTE]
    template <bool Defer = false>
    __attribute__((always_inline))
    void execute(uint64_t oid, uint32_t executed_qty)
    {
        cancel<Defer>(oid, executed_qty);
    }

    // [MODIFY]
    template <bool Defer = false>
    __attribute__((always_inline))
    void modify(uint64_t oid, uint64_t new_price, uint32_t new_qty)
    {
        size_t idx = hash(oid);
        size_t start_idx = idx;

        while (true)
        {
            if (!table[idx].valid)
                return;

            if (table[idx].order_id == oid)
            {
                if (table[idx].qty == 0)
                    return; // tombstone

                if constexpr (Defer) {
                    defer_tree_update(table[idx].price, table[idx].side, oid,
                                      -static_cast<int32_t>(table[idx].qty));
                } else {
                    remove_from_level(table[idx], table[idx].qty);
                }

                table[idx].price = new_price;
                table[idx].qty = new_qty;

                if constexpr (Defer) {
                    defer_tree_update(new_price, table[idx].side, oid,
                                      +static_cast<int32_t>(new_qty));
                    clearFastLink(table[idx]);
                } else {
                    add_to_level(table[idx], new_price, table[idx].side,
                                 oid, new_qty);
                }
                return;
            }

            idx = (idx + 1) & mask;
            if (idx == start_idx)
                return;
        }
    }

    // [CLEAR]
    void clear()
    {
        for (auto& node : table) {
            node.valid = false;
            node.qty = 0;
            clearFastLink(node);
        }

        bid_levels.clear();
        ask_levels.clear();
    }

    // [BBO]
    uint64_t get_best_bid() const
    {
        return bid_levels.empty() ? 0 : bid_levels.rbegin()->first;
    }

    uint64_t get_best_ask() const
    {
        return ask_levels.empty() ? 0 : ask_levels.begin()->first;
    }

    // [VALIDATION]
    uint64_t get_checksum() const
    {
        uint64_t checksum = 0;
        for (const auto& node : table)
        {
            if (node.valid && node.qty > 0)
            {
                uint64_t node_hash =
                    node.order_id ^ node.price ^ node.qty ^ node.side;
                checksum ^= node_hash;
            }
        }
        checksum ^= get_best_bid();
        checksum ^= get_best_ask();
        return checksum;
    }
};
