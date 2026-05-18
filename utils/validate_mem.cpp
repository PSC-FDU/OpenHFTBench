#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "common/hft_message.hpp"

namespace {

void print_usage(const char* argv0)
{
    std::cerr << "Usage: " << argv0 << " <input.bin> [count]\n"
              << "  input.bin  OpenHFTBench HftMessage binary file\n"
              << "  count      Number of messages to print (default: 20)\n";
}

bool parse_count(const char* text, std::size_t& count)
{
    try {
        count = static_cast<std::size_t>(std::stoull(text));
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) {
        print_usage(argv[0]);
        return 1;
    }

    std::size_t preview_count = 20;
    if (argc == 3 && !parse_count(argv[2], preview_count)) {
        std::cerr << "error: invalid preview count: " << argv[2] << '\n';
        return 1;
    }

    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "error: failed to open file: " << argv[1] << '\n';
        return 1;
    }

    const auto file_size = static_cast<std::size_t>(file.tellg());
    if (file_size % sizeof(HftMessage) != 0) {
        std::cerr << "warning: file size is not a multiple of " << sizeof(HftMessage)
                  << " bytes; trailing bytes will be ignored.\n";
    }

    const std::size_t total_messages = file_size / sizeof(HftMessage);
    file.seekg(0, std::ios::beg);

    const std::size_t to_print = std::min(preview_count, total_messages);
    std::vector<HftMessage> messages(to_print);
    file.read(reinterpret_cast<char*>(messages.data()), static_cast<std::streamsize>(to_print * sizeof(HftMessage)));

    std::cout << "File: " << argv[1] << '\n'
              << "Size (bytes): " << file_size << '\n'
              << "Total messages: " << total_messages << '\n'
              << "Preview count: " << to_print << "\n\n";

    for (std::size_t i = 0; i < messages.size(); ++i) {
        const auto& msg = messages[i];
        std::cout << "[" << std::setw(4) << i << "] "
                  << "ts=" << msg.timestamp
                  << " oid=" << msg.order_id
                  << " price=" << msg.price
                  << " qty=" << msg.qty
                  << " type=" << static_cast<int>(msg.type)
                  << " side=" << static_cast<int>(msg.side)
                  << '\n';
    }

    return 0;
}
