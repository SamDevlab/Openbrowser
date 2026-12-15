#include "experimental_renderer/renderer.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        const auto fixture = std::filesystem::path{OPENBROWSER_SOURCE_DIR} / "tests" / "experimental_renderer" / "fixtures" / "basic.html";
        std::ifstream input(fixture, std::ios::binary);
        Require(static_cast<bool>(input), "fixture opens locally");
        const std::string html{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};

        const auto dom = openbrowser::experimental_renderer::ParseHtml(html);
        bool found_title = false;
        bool found_class_attribute = false;
        for (const auto& node : dom) {
            if (node.kind == openbrowser::experimental_renderer::NodeKind::Text && node.text.find("Independent") != std::string::npos)
                found_title = true;
            if (node.kind == openbrowser::experimental_renderer::NodeKind::Element && node.name == "section" && node.attributes.contains("class"))
                found_class_attribute = true;
        }
        Require(found_title, "HTML parser retains decoded local text in DOM");
        Require(found_class_attribute, "HTML parser retains attributes");

        const auto first = openbrowser::experimental_renderer::RenderHtml(html, 160, 100);
        const auto second = openbrowser::experimental_renderer::RenderHtml(html, 160, 100);
        Require(first.pixels == second.pixels, "rendering is deterministic");
        Require(!first.display_list.empty(), "CSS/layout produce a display list");
        bool matched_background = false;
        bool text_item = false;
        bool hidden_text = false;
        for (const auto& item : first.display_list) {
            matched_background |= item.kind == openbrowser::experimental_renderer::DisplayItem::Kind::FillRect && item.color == openbrowser::experimental_renderer::Color{30, 150, 70};
            text_item |= item.kind == openbrowser::experimental_renderer::DisplayItem::Kind::Text && item.text.find("Independent") != std::string::npos;
            hidden_text |= item.kind == openbrowser::experimental_renderer::DisplayItem::Kind::Text && item.text.find("This text is hidden") != std::string::npos;
        }
        Require(matched_background, "class/descendant selector applies CSS background");
        Require(text_item, "laid out text reaches display list");
        Require(!hidden_text, "display:none suppresses the element subtree");

        const auto output = std::filesystem::temp_directory_path() / "openbrowser-experimental-renderer-test.ppm";
        openbrowser::experimental_renderer::WritePpm(first, output);
        std::ifstream ppm(output, std::ios::binary);
        std::string header;
        std::getline(ppm, header);
        Require(header == "P6", "renderer writes a binary PPM image");
        ppm.close();
        std::filesystem::remove(output);
        std::cout << "Experimental renderer regression checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Experimental renderer test failed: " << error.what() << "\n";
        return 1;
    }
}
