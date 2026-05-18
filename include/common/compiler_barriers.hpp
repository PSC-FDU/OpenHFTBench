#pragma once

#include <type_traits>
#include <cstdint>

// =========================================================
// Compiler Barriers (GCC/Clang)
// =========================================================
// Prevent the compiler from optimizing away benchmark-critical
// computations. Used in both native and gem5 simulation modes.

template <class Tp>
inline __attribute__((always_inline)) void DoNotOptimize(Tp const& value)
{
    asm volatile("" : : "r,m"(value) : "memory");
}

inline __attribute__((always_inline)) void ClobberMemory()
{
    asm volatile("" : : : "memory");
}
