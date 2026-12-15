#include "experimental_renderer/renderer.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: openbrowser_render_demo <local.html> <output.ppm>\n";
        return 2;
    }
    try {
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) throw std::runtime_error("could not open input HTML");
        const std::string html{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        const auto rendered = openbrowser::experimental_renderer::RenderHtml(html, 640, 360);
        openbrowser::experimental_renderer::WritePpm(rendered, argv[2]);
        std::cout << "Rendered " << rendered.dom.size() << " DOM nodes and "
                  << rendered.display_list.size() << " display items to " << argv[2] << "\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "render failed: " << error.what() << "\n";
        return 1;
    }
}
