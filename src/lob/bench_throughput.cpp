#include <benchmark/benchmark.h>

#include "common/hft_message.hpp"
#include "common/data_loader.hpp"
#include "lob/lob_hash_map.hpp"
#include "lob/lob_config.hpp"
#include "lob/lob_dispatch.hpp"

static std::string g_input_file = "lobster_data.bin";
static std::vector<HftMessage> g_data;

static void BM_LOB_Throughput(benchmark::State& state)
{
    if (g_data.empty()) {
        g_data = hft_benchmark::load_messages(g_input_file);
        if (g_data.empty()) { state.SkipWithError("No data loaded."); return; }
    }

    for (auto _ : state) {
        LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);
        for (const auto& msg : g_data) {
            dispatch_lob(msg, lob);
            uint64_t bid = lob.get_best_bid();
            uint64_t ask = lob.get_best_ask();
            uint64_t mid = (bid + ask) >> 1;
            int64_t spread = ask - bid;
            if (spread > 0 && mid > 0)
                benchmark::DoNotOptimize(mid);
        }
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * g_data.size());
    state.SetBytesProcessed(state.iterations() * g_data.size() * sizeof(HftMessage));
}
BENCHMARK(BM_LOB_Throughput);

int main(int argc, char** argv)
{
    ::benchmark::Initialize(&argc, argv);
    if (argc > 1) g_input_file = argv[1];
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
