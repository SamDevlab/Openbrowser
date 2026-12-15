#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t);

int main(int argc, char** argv) {
    std::vector<std::string> seeds{"", "<p class='a'>text</p>", "p { color: var(--x, red) }"};
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        if (!input) return 1;
        seeds.emplace_back(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    }
    std::uint32_t state = 0x5eed1234U;
    const auto next = [&state]() { state = state * 1664525U + 1013904223U; return state; };
    const auto run = [](const std::string& input) {
        return LLVMFuzzerTestOneInput(reinterpret_cast<const std::uint8_t*>(input.data()), input.size());
    };
    for (const auto& seed : seeds) if (run(seed)) return 1;
    for (unsigned i = 0; i < 2000; ++i) {
        auto input = seeds[next() % seeds.size()];
        const auto changes = 1U + next() % 8U;
        for (unsigned j = 0; j < changes; ++j) {
            const auto position = static_cast<std::size_t>(next()) % (input.size() + 1);
            const char byte = static_cast<char>(next() >> 24);
            if (position == input.size() || (next() & 1U)) input.insert(position, 1, byte);
            else input[position] = byte;
        }
        if (run(input)) return 1;
    }
    return 0;
}
