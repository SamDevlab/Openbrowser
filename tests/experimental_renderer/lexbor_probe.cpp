// Optional adapter experiment. Build instructions are in docs/experimental-parser-css.md.
#include "experimental_renderer/renderer.h"

#include <lexbor/html/html.h>
#include <lexbor/dom/interfaces/character_data.h>

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace openbrowser::experimental_renderer;

std::string Copy(const lxb_char_t* data, std::size_t size) {
    return data ? std::string(reinterpret_cast<const char*>(data), size) : std::string{};
}

void Append(lxb_dom_node_t* source, std::size_t parent, unsigned depth, std::vector<Node>& nodes) {
    if (depth > 128 || nodes.size() >= 16384) throw std::length_error("adapter limit");
    const auto type = lxb_dom_node_type(source);
    if (type != LXB_DOM_NODE_TYPE_ELEMENT && type != LXB_DOM_NODE_TYPE_TEXT) return;
    Node node;
    node.parent = parent;
    if (type == LXB_DOM_NODE_TYPE_ELEMENT) {
        auto* element = reinterpret_cast<lxb_dom_element_t*>(source);
        std::size_t length = 0;
        const auto* name = lxb_dom_element_local_name(element, &length);
        node.name = Copy(name, length);
        for (auto* attr = lxb_dom_element_first_attribute(element); attr; attr = lxb_dom_element_next_attribute(attr)) {
            const auto* key = lxb_dom_attr_local_name(attr, &length);
            const auto key_copy = Copy(key, length);
            const auto* value = lxb_dom_attr_value(attr, &length);
            node.attributes.emplace(key_copy, Copy(value, length));
        }
    } else {
        const auto* text = reinterpret_cast<lxb_dom_character_data_t*>(source);
        node.kind = NodeKind::Text;
        node.name = "#text";
        node.text = Copy(text->data.data, text->data.length);
    }
    const auto index = nodes.size();
    nodes.push_back(std::move(node));
    nodes[parent].children.push_back(index);
    for (auto* child = lxb_dom_node_first_child(source); child; child = lxb_dom_node_next(child))
        Append(child, index, depth + 1, nodes);
}

std::vector<Node> Adapt(const std::string& html) {
    auto* document = lxb_html_document_create();
    if (!document) throw std::runtime_error("document allocation failed");
    const auto status = lxb_html_document_parse(document, reinterpret_cast<const lxb_char_t*>(html.data()), html.size());
    if (status != LXB_STATUS_OK) {
        lxb_html_document_destroy(document);
        throw std::runtime_error("Lexbor parse failed");
    }
    try {
        std::vector<Node> nodes{Node{NodeKind::Element, "#document", {}, {}, {}, 0, 0, html.size()}};
        auto* root = lxb_dom_interface_node(document);
        for (auto* child = lxb_dom_node_first_child(root); child; child = lxb_dom_node_next(child))
            Append(child, 0, 1, nodes);
        lxb_html_document_destroy(document);
        return nodes;
    } catch (...) {
        lxb_html_document_destroy(document);
        throw;
    }
}
}  // namespace

int main() {
    const std::string html = "<!doctype html><title>T</title><p id=x>one<p>two &amp; three";
    try {
        const auto nodes = Adapt(html);
        bool found_id = false, found_text = false;
        for (const auto& node : nodes) {
            if (node.attributes.contains("id") && node.attributes.at("id") == "x") found_id = true;
            if (node.text == "two & three") found_text = true;
        }
        if (!found_id || !found_text) return 1;
        std::cout << "Lexbor adapter nodes " << nodes.size() << '\n';
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
