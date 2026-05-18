#include <benchmark/benchmark.h>
#include <algorithm>
#include <numeric>

#ifdef _MSC_VER
#include <intrin.h>
#else
#include <x86intrin.h>
#endif

#include "common/hft_message.hpp"
#include "common/data_loader.hpp"
#include "common/compiler_barriers.hpp"
#include "lob/lob_hash_map.hpp"
#include "lob/lob_config.hpp"
#include "lob/lob_dispatch.hpp"
#include "strategy/strategy_state.hpp"
#include "strategy/strategy_dispatch.hpp"

static std::string g_input_file = "lobster_data.bin";
static std::vector<HftMessage> g_data;

// Full pipeline: LOB update → BBO read → Strategy → Decision integration
__attribute__((always_inline))
inline void pipeline_step(const HftMessage& msg, LimitOrderBook& lob, StrategyState& state)
{
    dispatch_lob(msg, lob);
    uint64_t bid = lob.get_best_bid();
    uint64_t ask = lob.get_best_ask();
    process_dispatch(msg, state);
    uint64_t mid = (bid + ask) >> 1;
    int64_t spread = ask - bid;
    if (spread > 0 && mid > 0) {
        benchmark::DoNotOptimize(mid);
        benchmark::DoNotOptimize(state.pnl);
    }
}

static void BM_Pipeline_Throughput(benchmark::State& state)
{
    if (g_data.empty()) {
        g_data = hft_benchmark::load_messages(g_input_file);
        if (g_data.empty()) { state.SkipWithError("No data loaded."); return; }
    }
    for (auto _ : state) {
        LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);
        StrategyState strategy_state;
        for (const auto& msg : g_data)
            pipeline_step(msg, lob, strategy_state);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * g_data.size());
    state.SetBytesProcessed(state.iterations() * g_data.size() * sizeof(HftMessage));
}

static void BM_Pipeline_Latency(benchmark::State& state)
{
    if (g_data.empty()) {
        g_data = hft_benchmark::load_messages(g_input_file);
        if (g_data.empty()) { state.SkipWithError("No data loaded."); return; }
    }
    for (auto _ : state) {
        LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);
        StrategyState strategy_state;
        std::vector<uint64_t> latencies;
        latencies.reserve(g_data.size());

        for (const auto& msg : g_data) {
            uint64_t start = __rdtsc();
            pipeline_step(msg, lob, strategy_state);
            latencies.push_back(__rdtsc() - start);
        }

        if (!latencies.empty()) {
            std::sort(latencies.begin(), latencies.end());
            double sum = std::accumulate(latencies.begin(), latencies.end(), 0.0);
            state.counters["Cyc_Avg"]  = sum / latencies.size();
            state.counters["Cyc_P50"]  = latencies[latencies.size() * 0.50];
            state.counters["Cyc_P99"]  = latencies[latencies.size() * 0.99];
            state.counters["Cyc_P999"] = latencies[latencies.size() * 0.999];
            state.counters["Cyc_Max"]  = latencies.back();
        }
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * g_data.size());
    state.SetBytesProcessed(state.iterations() * g_data.size() * sizeof(HftMessage));
}

BENCHMARK(BM_Pipeline_Throughput);
BENCHMARK(BM_Pipeline_Latency);

int main(int argc, char** argv)
{
    ::benchmark::Initialize(&argc, argv);
    if (argc > 1) g_input_file = argv[1];
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
