#pragma once

#include <vector>
#include <fstream>
#include <iostream>
#include <string>
#include <cstring>

#include "common/hft_message.hpp"
#include "common/compiler_barriers.hpp"

namespace hft_benchmark {

// =========================================================
// Data Loading Utilities
// =========================================================

// Load HftMessage binary file into a vector.
inline std::vector<HftMessage> load_messages(const std::string& path)
{
    std::cout << "[Info] Loading data from: " << path << " ..." << std::endl;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "[Error] Failed to open file: " << path
                  << " (" << strerror(errno) << ")" << std::endl;
        exit(1);
    }

    size_t size = file.tellg();
    file.seekg(0, std::ios::beg);
    size_t count = size / sizeof(HftMessage);

    if (size % sizeof(HftMessage) != 0) {
        std::cerr << "[Warning] File size is not a multiple of 32 bytes!" << std::endl;
    }

    std::vector<HftMessage> data(count);
    file.read(reinterpret_cast<char*>(data.data()), size);
    file.close();

    std::cout << "[Success] Loaded " << count << " messages ("
              << size / 1024.0 / 1024.0 << " MB)." << std::endl;
    return data;
}

// Initialize a working buffer from source data.
// Ring mode: fixed-size ring buffer; Linear mode: same size as data.
inline std::vector<HftMessage> init_buffer(
    const std::vector<HftMessage>& data,
    bool use_ring,
    size_t ring_size)
{
    size_t buf_size = use_ring ? ring_size : data.size();
    std::vector<HftMessage> buffer(buf_size);

    std::cout << "[Setup] Mode: " << (use_ring ? "RING" : "LINEAR")
              << ". Buffer Size: " << (buf_size * sizeof(HftMessage)) / 1024 / 1024
              << " MB" << std::endl;

    for (size_t i = 0; i < buffer.size(); ++i) {
        copy_hft_message(buffer[i], data[i % data.size()]);
        DoNotOptimize(buffer[i]);
    }
    return buffer;
}

} // namespace hft_benchmark
