#pragma once

#include <iostream>
#include <iomanip>
#include <array>
#include "gem5/gem5_read_stat.hpp"

namespace hft_benchmark {

class PerEventProfiler {
public:
    static constexpr int NUM_EVENT_TYPES = 10;
    static constexpr int NUM_STATS = static_cast<int>(StatId::MAX_STATS);

private:
    std::array<std::array<uint64_t, NUM_STATS>, NUM_EVENT_TYPES> stat_totals{};
    std::array<uint64_t, NUM_EVENT_TYPES> event_counts{};
    bool in_event = false;
    uint8_t current_event_type = 0;
    std::array<uint64_t, NUM_STATS> start_stats{};

#ifdef PHASE_PROFILING
    std::array<std::array<uint64_t, NUM_STATS>, NUM_EVENT_TYPES> hash_phase_totals{};
    std::array<std::array<uint64_t, NUM_STATS>, NUM_EVENT_TYPES> tree_phase_totals{};
    std::array<uint64_t, NUM_STATS> mid_stats{};
#endif

public:
    void begin_event(uint8_t event_type) {
#if defined(GEM5_SIMULATION) && defined(PER_EVENT_STATS)
        if (in_event || event_type >= NUM_EVENT_TYPES) return;
        in_event = true;
        current_event_type = event_type;
        for (int i = 0; i < NUM_STATS; ++i)
            start_stats[i] = read_gem5_stat(static_cast<StatId>(i));
#else
        (void)event_type;
#endif
    }

    void mid_event() {
#if defined(GEM5_SIMULATION) && defined(PER_EVENT_STATS) && defined(PHASE_PROFILING)
        if (!in_event) return;
        for (int i = 0; i < NUM_STATS; ++i) {
            mid_stats[i] = read_gem5_stat(static_cast<StatId>(i));
            hash_phase_totals[current_event_type][i] += (mid_stats[i] - start_stats[i]);
        }
#endif
    }

    void end_event() {
#if defined(GEM5_SIMULATION) && defined(PER_EVENT_STATS)
        if (!in_event) return;
        for (int i = 0; i < NUM_STATS; ++i) {
            uint64_t end_val = read_gem5_stat(static_cast<StatId>(i));
#ifdef PHASE_PROFILING
            tree_phase_totals[current_event_type][i] += (end_val - mid_stats[i]);
#endif
            stat_totals[current_event_type][i] += (end_val - start_stats[i]);
        }
        event_counts[current_event_type]++;
        in_event = false;
#endif
    }

    void print_report() const {
#if defined(GEM5_SIMULATION) && defined(PER_EVENT_STATS)
        static const char* stat_names[NUM_STATS] = {
            "L1D_Hits", "L1D_Misses", "L1I_Misses", "L2_Hits", "L2_Misses",
            "L3_Hits", "L3_Misses", "Prefetch_Issued", "Prefetch_Useful",
            "Prefetch_Late", "Prefetch_HitInCache", "Prefetch_HitInMSHR",
            "SimInsts", "NumCycles", "L1D_MshrHits", "Branch_CondPred",
            "Branch_CondIncorr", "Branch_IndMisp", "Branch_Lookups", "Branch_Squashes"
        };

        std::cout << "\n========================================================================="
                  << "\n                     PER-EVENT PERFORMANCE PROFILING REPORT              "
                  << "\n=========================================================================" << std::endl;

        for (int e = 0; e < NUM_EVENT_TYPES; ++e) {
            if (event_counts[e] == 0) continue;
            std::cout << "\n--- Event Type: " << e << " (Count: " << event_counts[e] << ") ---\n";

            // Overall stats
            std::cout << "[Overall]\n"
                      << std::left << std::setw(25) << "Stat Name" << " | "
                      << std::setw(15) << "Total Delta" << " | " << "Avg Per Event\n"
                      << std::string(70, '-') << "\n";
            for (int i = 0; i < NUM_STATS; ++i) {
                uint64_t total = stat_totals[e][i];
                if (total == 0) continue;
                std::cout << std::left << std::setw(25) << stat_names[i]
                          << " | " << std::left << std::setw(15) << total
                          << " | " << std::fixed << std::setprecision(2)
                          << static_cast<double>(total) / event_counts[e] << "\n";
            }

#ifdef PHASE_PROFILING
            // Hash phase stats
            std::cout << "[Hash Phase]\n"
                      << std::left << std::setw(25) << "Stat Name" << " | "
                      << std::setw(15) << "Total Delta" << " | " << "Avg Per Event\n"
                      << std::string(70, '-') << "\n";
            for (int i = 0; i < NUM_STATS; ++i) {
                uint64_t total = hash_phase_totals[e][i];
                if (total == 0) continue;
                std::cout << std::left << std::setw(25) << stat_names[i]
                          << " | " << std::left << std::setw(15) << total
                          << " | " << std::fixed << std::setprecision(2)
                          << static_cast<double>(total) / event_counts[e] << "\n";
            }

            // Tree phase stats
            std::cout << "[Tree Phase]\n"
                      << std::left << std::setw(25) << "Stat Name" << " | "
                      << std::setw(15) << "Total Delta" << " | " << "Avg Per Event\n"
                      << std::string(70, '-') << "\n";
            for (int i = 0; i < NUM_STATS; ++i) {
                uint64_t total = tree_phase_totals[e][i];
                if (total == 0) continue;
                std::cout << std::left << std::setw(25) << stat_names[i]
                          << " | " << std::left << std::setw(15) << total
                          << " | " << std::fixed << std::setprecision(2)
                          << static_cast<double>(total) / event_counts[e] << "\n";
            }
#endif
        }
        std::cout << "=========================================================================\n" << std::endl;
#endif
    }
};

extern PerEventProfiler global_profiler;

} // namespace hft_benchmark
