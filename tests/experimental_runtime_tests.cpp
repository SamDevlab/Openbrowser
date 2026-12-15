#include "experimental_runtime/runtime.h"

#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace openbrowser::experimental_runtime;

namespace {
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void Run(Document& doc, const std::string& code) {
    const auto result = doc.Run(code);
    if (!result.ok) throw std::runtime_error(result.error);
}
}

int main() {
    try {
        Document doc("<html><body><p id='count'>Before</p><button id='go'>Go</button></body></html>");
        Run(doc, R"(
            if (typeof process !== 'undefined' || typeof require !== 'undefined' ||
                typeof fetch !== 'undefined' || typeof std !== 'undefined' ||
                typeof __obNative !== 'undefined') throw Error('host binding');
            document.getElementById('go').addEventListener('click', () => {
                document.querySelector('#count').textContent = 'Olá';
            });
        )");
        const auto before = doc.Render(320, 180);
        Require(doc.Click("go").ok, "click failed");
        Require(doc.Html().find("Olá") != std::string::npos, "text mutation missing");
        Require(before.pixels != doc.Render(320, 180).pixels, "render did not change");
        Require(!doc.Click("missing").ok, "missing click accepted");
        Run(doc, R"(
            const count = document.getElementById('count');
            const go = document.getElementById('go');
            go.setAttribute('title', 'updated');
            if (go.getAttribute('title') !== 'updated') throw Error('attribute');
            try { go.setAttribute('onclick', 'bad'); throw Error('accepted'); }
            catch (e) { if (!(e instanceof TypeError)) throw e; }
        )");
        Document lifetime("<div id='outer'><span id='inner'>old</span></div>");
        Run(lifetime, R"(
            const inner = document.getElementById('inner');
            document.getElementById('outer').textContent = 'new';
            try { inner.textContent; throw Error('accepted'); }
            catch (e) { if (!(e instanceof ReferenceError)) throw e; }
        )");
        Document order("<p id='log'></p>");
        Run(order, R"(
            const log = document.getElementById('log');
            log.textContent = 'A';
            setTimeout(() => { log.textContent += 'C'; queueMicrotask(() => log.textContent += 'D'); }, 2);
            const cancelled = setTimeout(() => log.textContent += 'X', 0);
            clearTimeout(cancelled);
            setTimeout(() => log.textContent += 'E', 2);
            queueMicrotask(() => log.textContent += 'B');
        )");
        Require(order.Html().find("AB") != std::string::npos, "microtask order");
        Require(order.Drain().ok && order.Html().find("ABCDE") != std::string::npos, "timer order");
        Require(!order.Run("throw Error('test')").ok, "exception lost");
        Require(!order.Run("queueMicrotask(() => { throw Error('microtask'); })").ok,
                "microtask exception lost");
        Limits short_budget; short_budget.budget_ms = 10;
        Document bounded("<p>test</p>", short_budget);
        Require(!bounded.Run("while (true) {}").ok, "execution budget missing");
        Require(!bounded.Run("new ArrayBuffer(1024 * 1024 * 1024)").ok, "memory budget missing");
        std::atomic_bool cancelled{false};
        Limits cancel; cancel.cancelled = &cancelled;
        Document stopped("<p>test</p>", cancel);
        cancelled.store(true);
        Require(!stopped.Run("1").ok && !stopped.Drain().ok && !stopped.Click("x").ok,
                "cancellation missing");
        std::cout << "Experimental runtime tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
