#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>

#include "experimental_renderer/renderer.h"

namespace openbrowser::experimental_runtime {

struct Limits {
    std::size_t memory_bytes{16 * 1024 * 1024};
    std::size_t stack_bytes{256 * 1024};
    std::size_t source_bytes{1024 * 1024};
    std::size_t nodes{10000};
    std::size_t jobs{1000};
    unsigned budget_ms{100};
    const std::atomic_bool* cancelled{nullptr};
};

struct Result {
    bool ok{false};
    std::string error;
};

// Thread-confined local document. Handles expire when their nodes are removed.
// The cancellation flag may be set from another thread and must outlive this object.
class Document {
public:
    explicit Document(const std::string& html, Limits limits = {});
    ~Document();
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    [[nodiscard]] Result Run(const std::string& script);
    [[nodiscard]] Result Click(const std::string& id);
    // Drains the bounded virtual timer queue and associated microtasks.
    [[nodiscard]] Result Drain();
    [[nodiscard]] std::string Html() const;
    [[nodiscard]] experimental_renderer::RenderResult Render(int width, int height) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace openbrowser::experimental_runtime
