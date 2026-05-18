#pragma once
#include <cstddef>

// Conservative publication defaults for the two released LOB realizations.
// These values are intentionally sized for the paper's released traces and are
// meant to be safe starting points rather than universally optimal choices.
//
// For new datasets, re-size them with utils/analyze_lob_profile.py.

namespace lob_config {

// HashMap implementation:
// open addressing + tombstones, so capacity should cover the total unique
// order-id footprint rather than only the peak live set.
static constexpr size_t HASHMAP_LOB_SIZE = 8388608;    // 2^23

// Lower-fidelity baseline implementation:
// memory is released on erase, so this tracks the peak live set more closely.
static constexpr size_t LINKEDLIST_LOB_SIZE = 250000;

#ifdef LOB_IMPL_LINKED_LIST
static constexpr size_t DEFAULT_LOB_SIZE = LINKEDLIST_LOB_SIZE;
#else
static constexpr size_t DEFAULT_LOB_SIZE = HASHMAP_LOB_SIZE;
#endif

} // namespace lob_config
