#include "common/hft_message.hpp"
#include "common/compiler_barriers.hpp"
#include "common/data_loader.hpp"
#include "common/validation.hpp"
#include "gem5/gem5_ops.hpp"
#include "lob/lob_dispatch.hpp"
#include "lob/lob_config.hpp"

#ifdef LOB_IMPL_LINKED_LIST
#include "lob/lob_linked_list.hpp"
#define LOB_IMPL_NAME "LinkedList (Baseline)"
#else
#include "lob/lob_hash_map.hpp"
#define LOB_IMPL_NAME "HashMap (Optimized)"
#endif

int main(int argc, char** argv)
{
    std::string input_file = (argc > 1) ? argv[1] : "lobster_data.bin";
    int iterations = (argc > 2) ? std::stoi(argv[2]) : 1;

    auto data = hft_benchmark::load_messages(input_file);

    std::cout << "[Gem5] Implementation: " << LOB_IMPL_NAME << std::endl;
    std::cout << "[Gem5] Starting simulation for " << iterations << " iteration(s)." << std::endl;

    m5_reset_stats();

    LimitOrderBook lob(lob_config::DEFAULT_LOB_SIZE);

    for (int iter = 0; iter < iterations; ++iter) {
        if (iter > 0) lob.clear();

        for (const auto& msg : data) {
            dispatch_lob(msg, lob);

            // Strategy dependency chain: force Store-to-Load forwarding
            uint64_t bid = lob.get_best_bid();
            uint64_t ask = lob.get_best_ask();
            uint64_t mid = (bid + ask) >> 1;
            int64_t spread = ask - bid;
            if (spread > 0 && mid > 0)
                DoNotOptimize(mid);
        }
        ClobberMemory();
    }

    m5_dump_stats();
    std::cout << "[Gem5] ROI finished." << std::endl;

#ifdef ENABLE_VALIDATION
    hft_benchmark::print_lob_validation(
        static_cast<uint64_t>(iterations) * data.size(), lob);
#endif

    return 0;
}
