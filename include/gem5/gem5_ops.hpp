#pragma once

#include <cstdint>

// =========================================================
// Gem5 Magic Operations
// =========================================================
// Wrappers around gem5's m5ops library for simulation control.
// In native mode, all operations compile to no-ops.

#if defined(GEM5_SIMULATION)

#include <gem5/m5ops.h>

inline void m5_reset_stats() { ::m5_reset_stats(0, 0); }
inline void m5_dump_stats()  { ::m5_dump_stats(0, 0); }
inline void m5_exit()        { ::m5_exit(0); }

#else

inline void m5_reset_stats() {}
inline void m5_dump_stats()  {}
inline void m5_exit()        {}

#endif
