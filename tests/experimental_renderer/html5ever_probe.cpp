// Optional standalone probe. See docs/experimental-parser-css.md.
#include "experimental_renderer/renderer.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace openbrowser::experimental_renderer;
using Append = std::size_t (*)(void*, std::size_t, std::uint8_t,
    const std::uint8_t*, std::size_t, const std::uint8_t*, std::size_t);
using Attribute = bool (*)(void*, std::size_t, const std::uint8_t*, std::size_t,
    const std::uint8_t*, std::size_t);
extern "C" bool ob_html5ever_probe(const std::uint8_t*, std::size_t, void*, Append, Attribute);

namespace {
std::string Copy(const std::uint8_t* bytes, std::size_t size) {
    return {reinterpret_cast<const char*>(bytes), size};
}

std::size_t AppendNode(void* context, std::size_t parent, std::uint8_t kind,
    const std::uint8_t* name, std::size_t name_size, const std::uint8_t* text, std::size_t text_size) noexcept {
    try {
        auto& nodes = *static_cast<std::vector<Node>*>(context);
        if (parent >= nodes.size() || kind > 1) return std::numeric_limits<std::size_t>::max();
        Node node;
        node.kind = kind == 0 ? NodeKind::Element : NodeKind::Text;
        node.name = Copy(name, name_size);
        node.text = Copy(text, text_size);
        node.parent = parent;
        const auto index = nodes.size();
        nodes.push_back(std::move(node));
        nodes[parent].children.push_back(index);
        return index;
    } catch (...) { return std::numeric_limits<std::size_t>::max(); }
}

bool AppendAttribute(void* context, std::size_t index, const std::uint8_t* key, std::size_t key_size,
    const std::uint8_t* value, std::size_t value_size) noexcept {
    try {
        auto& nodes = *static_cast<std::vector<Node>*>(context);
        if (index >= nodes.size()) return false;
        nodes[index].attributes.emplace(Copy(key, key_size), Copy(value, value_size));
        return true;
    } catch (...) { return false; }
}

std::vector<Node> Adapt(const std::string& html) {
    std::vector<Node> nodes{Node{NodeKind::Element, "#document", {}, {}, {}, 0, 0, html.size()}};
    if (!ob_html5ever_probe(reinterpret_cast<const std::uint8_t*>(html.data()), html.size(),
            &nodes, AppendNode, AppendAttribute)) throw std::runtime_error("html5ever adapter rejected input");
    return nodes;
}

void RequireRejected(const std::string& html) {
    try { static_cast<void>(Adapt(html)); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error("expected adapter rejection");
}

void Benchmark() {
    using Clock = std::chrono::steady_clock;
    constexpr int samples = 7, iterations = 5;
    std::size_t checksum = 0;
    std::cout << "{\n  \"schema\": \"openbrowser.html5ever-comparison.v1\",\n"
                 "  \"html5ever\": \"0.27.0\",\n  \"rcdom\": \"0.3.0\",\n"
                 "  \"samples_per_fixture\": 7,\n  \"iterations_per_sample\": 5,\n  \"fixtures\": [\n";
    bool first = true;
    for (const int rows : {50, 500, 2000}) {
        std::string html = "<!doctype html><html><head><title>Fixture</title></head><body><ul>";
        for (int i = 0; i < rows; ++i)
            html += "<li data-id='" + std::to_string(i) + "'>Item &amp; value</li>";
        html += "</ul></body></html>";
        const auto native = [&] {
            auto result = ParseHtmlDetailed(html);
            if (result.limit_reached) throw std::runtime_error("native limit reached");
            checksum += result.nodes.size();
        };
        const auto rust = [&] { checksum += Adapt(html).size(); };
        native(); rust();
        std::vector<double> native_ms, rust_ms;
        const auto measure = [&](const auto& run) {
            const auto start = Clock::now();
            for (int i = 0; i < iterations; ++i) run();
            return std::chrono::duration<double, std::milli>(Clock::now() - start).count() / iterations;
        };
        for (int i = 0; i < samples; ++i) {
            if (i % 2 == 0) { native_ms.push_back(measure(native)); rust_ms.push_back(measure(rust)); }
            else { rust_ms.push_back(measure(rust)); native_ms.push_back(measure(native)); }
        }
        std::sort(native_ms.begin(), native_ms.end());
        std::sort(rust_ms.begin(), rust_ms.end());
        if (!first) std::cout << ",\n";
        first = false;
        std::cout << "    {\"rows\": " << rows << ", \"input_bytes\": " << html.size()
            << std::fixed << std::setprecision(4)
            << ", \"native_ms\": {\"min\": " << native_ms.front() << ", \"median\": " << native_ms[samples / 2]
            << ", \"max\": " << native_ms.back() << "}, \"html5ever_adapter_ms\": {\"min\": " << rust_ms.front()
            << ", \"median\": " << rust_ms[samples / 2] << ", \"max\": " << rust_ms.back() << "}}";
    }
    std::cout << "\n  ],\n  \"checksum\": " << checksum << "\n}\n";
}
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--benchmark") { Benchmark(); return 0; }
        const auto nodes = Adapt("<!doctype html><title>T</title><p id=x>one<p>two &amp; three");
        bool found_id = false, found_text = false, found_body = false;
        for (const auto& node : nodes) {
            if (node.attributes.contains("id") && node.attributes.at("id") == "x") found_id = true;
            if (node.text == "two & three") found_text = true;
            if (node.name == "body") found_body = true;
        }
        if (!found_id || !found_text || !found_body) return 1;
        RequireRejected(std::string(1024 * 1024 + 1, 'x'));
        RequireRejected(std::string(1, static_cast<char>(0xff)));
        std::string nested;
        for (int i = 0; i < 130; ++i) nested += "<div>";
        RequireRejected(nested);
        std::cout << "html5ever adapter nodes " << nodes.size() << '\n';
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
