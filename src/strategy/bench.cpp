#include <benchmark/benchmark.h>

#include "common/hft_message.hpp"
#include "common/data_loader.hpp"
#include "strategy/strategy_state.hpp"
#include "strategy/strategy_dispatch.hpp"

static std::string g_input_file = "lobster_data.bin";
static std::vector<HftMessage> g_data;

static void BM_Strategy_Dispatch(benchmark::State& state)
{
    if (g_data.empty()) {
        g_data = hft_benchmark::load_messages(g_input_file);
        if (g_data.empty()) { state.SkipWithError("No data loaded."); return; }
    }

    for (auto _ : state) {
        StrategyState strategy_state;
        for (const auto& msg : g_data)
            process_dispatch(msg, strategy_state);
        benchmark::DoNotOptimize(strategy_state.pnl);
        benchmark::DoNotOptimize(strategy_state.position);
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * g_data.size());
}
BENCHMARK(BM_Strategy_Dispatch);

int main(int argc, char** argv)
{
    ::benchmark::Initialize(&argc, argv);
    if (argc > 1) g_input_file = argv[1];
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
