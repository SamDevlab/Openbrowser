#include "experimental_runtime/runtime.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "Usage: openbrowser_interactive_demo local.html local.js element-id output-prefix\n";
        return 2;
    }
    try {
        const auto read = [](const std::filesystem::path& path) {
            if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 1024 * 1024)
                throw std::runtime_error("Expected a local file of at most 1 MiB");
            std::ifstream input(path, std::ios::binary);
            if (!input) throw std::runtime_error("Cannot open input");
            return std::string(std::istreambuf_iterator<char>(input), {});
        };
        openbrowser::experimental_runtime::Document doc(read(argv[1]));
        const auto result = doc.Run(read(argv[2]));
        if (!result.ok) throw std::runtime_error(result.error);
        openbrowser::experimental_renderer::WritePpm(doc.Render(640, 360), std::string(argv[4]) + "-before.ppm");
        const auto click = doc.Click(argv[3]);
        if (!click.ok) throw std::runtime_error(click.error);
        const auto drain = doc.Drain();
        if (!drain.ok) throw std::runtime_error(drain.error);
        openbrowser::experimental_renderer::WritePpm(doc.Render(640, 360), std::string(argv[4]) + "-after.ppm");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
