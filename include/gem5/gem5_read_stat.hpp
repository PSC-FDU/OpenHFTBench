#pragma once

#include <cstdint>

#ifdef GEM5_SIMULATION
#include <gem5/m5ops.h>
#endif

// Must match the switch statement in gem5/src/sim/pseudo_inst.cc
enum class StatId : uint64_t {
    L1D_Hits            = 0,
    L1D_Misses          = 1,
    L1I_Misses          = 2,
    L2_Hits             = 3,
    L2_Misses           = 4,
    L3_Hits             = 5,
    L3_Misses           = 6,
    Prefetch_Issued     = 7,
    Prefetch_Useful     = 8,
    Prefetch_Late       = 9,
    Prefetch_HitInCache = 10,
    Prefetch_HitInMSHR  = 11,
    SimInsts            = 12,
    NumCycles           = 13,
    L1D_MshrHits        = 14,
    Branch_CondPred     = 15,
    Branch_CondIncorr   = 16,
    Branch_IndMisp      = 17,
    Branch_Lookups      = 18,
    Branch_Squashes     = 19,
    
    // Total number of stats
    MAX_STATS           = 20
};

inline uint64_t read_gem5_stat(StatId id) {
#ifdef GEM5_SIMULATION
    return m5_read_stat(static_cast<uint64_t>(id));
#else
    return 0;
#endif
}
