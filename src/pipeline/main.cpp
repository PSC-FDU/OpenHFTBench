#include "common/data_loader.hpp"
#include "pipeline/pipeline_runners.hpp"
#include "pipeline/per_event_profiler.hpp"

namespace hft_benchmark { PerEventProfiler global_profiler; }

int main(int argc, char** argv)
{
    std::string input_file = (argc > 1) ? argv[1] : "lobster_data.bin";
    int iterations = (argc > 2) ? std::stoi(argv[2]) : 1;

    auto data = hft_benchmark::load_messages(input_file);

#ifdef USE_RING_BUFFER
    auto buffer = hft_benchmark::init_buffer(data, true, RING_BUFFER_SIZE);
    using Addressing = RingAddressing;
#else
    auto buffer = hft_benchmark::init_buffer(data, false, 0);
    using Addressing = LinearAddressing;
#endif

    std::cout << "[Pipeline] Addressing Policy:   " << Addressing::name << std::endl;
    std::cout << "[Pipeline] LOB Implementation:  " << PIPELINE_LOB_IMPL_NAME << std::endl;

    uint64_t total_ops = static_cast<uint64_t>(iterations) * data.size();
    SharedState shared_state;

#ifdef USE_DMA_MODE
    run_pipeline_dma_multithread<Addressing>(data, buffer, shared_state, total_ops);
#else
    run_pipeline_single_thread<Addressing>(data, buffer, total_ops);
#endif

    hft_benchmark::global_profiler.print_report();
    std::cout << "[Pipeline] Simulation finished." << std::endl;
    return 0;
}
