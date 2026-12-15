#include "experimental_runtime/runtime.h"

extern "C" {
#include "quickjs.h"
}

#include <algorithm>
#include <chrono>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace openbrowser::experimental_runtime {
namespace {
using experimental_renderer::Node;
using experimental_renderer::NodeKind;
using Clock = std::chrono::steady_clock;

bool AllowedAttribute(const std::string& name) {
    return name == "id" || name == "class" || name == "title" ||
           name == "style" || name == "aria-label";
}

std::string Escape(const std::string& value, bool attribute) {
    std::string out;
    for (const char c : value) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (attribute && c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

bool VoidElement(const std::string& name) {
    return name == "area" || name == "base" || name == "br" || name == "col" ||
           name == "embed" || name == "hr" || name == "img" || name == "input" ||
           name == "link" || name == "meta" || name == "param" || name == "source" ||
           name == "track" || name == "wbr";
}

// The closures retain the native operations. No OS, network or module bindings
// are installed. Timers use virtual time and run only when Drain is requested.
constexpr const char* Bootstrap = R"JS(
(function(n) {
  "use strict";
  delete globalThis.__obNative;
  const listeners = new Map(), timers = [];
  let nextTimer = 1, now = 0, microFailed = false, microError;
  class Element {
    constructor(id) { Object.defineProperty(this, "_id", {value: id}); }
    get textContent() { return n.text(this._id); }
    set textContent(v) { n.setText(this._id, String(v)); }
    getAttribute(k) { return n.attr(this._id, String(k)); }
    setAttribute(k, v) { n.setAttr(this._id, String(k), String(v)); }
    addEventListener(type, fn) {
      n.check(this._id);
      if (type !== "click" || typeof fn !== "function") throw new TypeError("Only click listeners are supported");
      if (!listeners.has(this._id)) listeners.set(this._id, []);
      const list = listeners.get(this._id);
      if (list.length >= 64 || listenerCount >= 1024) throw new RangeError("Listener limit");
      list.push(fn); listenerCount++;
    }
  }
  let listenerCount = 0;
  const wrap = id => id ? new Element(id) : null;
  const byId = id => wrap(n.find(String(id)));
  const document = Object.freeze({
    getElementById: byId,
    querySelector(s) {
      s = String(s);
      if (!/^#[A-Za-z0-9_-]+$/.test(s)) throw new TypeError("Only ID selectors are supported");
      return byId(s.slice(1));
    }
  });
  Object.defineProperty(globalThis, "document", {value: document});
  Object.defineProperty(globalThis, "setTimeout", {value(fn, delay = 0) {
    if (typeof fn !== "function") throw new TypeError("Timer callback required");
    delay = Number(delay);
    if (!Number.isFinite(delay) || delay < 0 || delay > 60000 || timers.length >= 1024)
      throw new RangeError("Timer limit");
    const id = nextTimer++;
    timers.push({id, due: now + Math.floor(delay), fn});
    return id;
  }});
  Object.defineProperty(globalThis, "clearTimeout", {value(id) {
    const i = timers.findIndex(t => t.id === id);
    if (i >= 0) timers.splice(i, 1);
  }});
  Object.defineProperty(globalThis, "queueMicrotask", {value(fn) {
    if (typeof fn !== "function") throw new TypeError("Microtask callback required");
    Promise.resolve().then(() => {
      try { fn(); } catch (e) { if (!microFailed) { microFailed = true; microError = e; } }
    });
  }});
  Object.defineProperty(globalThis, "__obCheckJobs", {value() {
    if (microFailed) {
      const error = microError; microFailed = false; microError = undefined; throw error;
    }
  }});
  Object.defineProperty(globalThis, "__obClick", {value(id) {
    const el = byId(id);
    if (!el) throw new ReferenceError("Element not found");
    for (const fn of [...(listeners.get(el._id) || [])]) {
      n.check(el._id);
      fn.call(el, Object.freeze({type: "click", target: el}));
    }
  }});
  Object.defineProperty(globalThis, "__obStep", {value() {
    if (!timers.length) return false;
    timers.sort((a,b) => a.due - b.due || a.id - b.id);
    const t = timers.shift(); now = t.due; t.fn(); return true;
  }});
})(globalThis.__obNative);
)JS";
}  // namespace

struct Document::Impl {
    Limits limits;
    std::vector<Node> nodes;
    std::vector<bool> alive;
    std::size_t mutation_bytes_left{0};
    JSRuntime* rt{nullptr};
    JSContext* ctx{nullptr};
    Clock::time_point deadline{};

    static Impl& Self(JSContext* c) { return *static_cast<Impl*>(JS_GetContextOpaque(c)); }
    static int Interrupt(JSContext*, void* opaque) {
        const auto& self = *static_cast<Impl*>(opaque);
        return (self.limits.cancelled && self.limits.cancelled->load()) ||
               Clock::now() >= self.deadline;
    }
    void Start() { deadline = Clock::now() + std::chrono::milliseconds(limits.budget_ms); }
    bool Handle(JSContext* c, int argc, JSValueConst* argv, std::size_t& index) const {
        int id = 0;
        if (argc < 1 || JS_ToInt32(c, &id, argv[0]) < 0 || id < 1 ||
            static_cast<std::size_t>(id) >= alive.size() || !alive[static_cast<std::size_t>(id)] ||
            nodes[static_cast<std::size_t>(id)].kind != NodeKind::Element) {
            JS_ThrowReferenceError(c, "Expired or invalid element");
            return false;
        }
        index = static_cast<std::size_t>(id);
        return true;
    }
    static bool String(JSContext* c, JSValueConst value, std::string& out) {
        size_t len = 0;
        const char* p = JS_ToCStringLen(c, &len, value);
        if (!p) return false;
        const auto& self = Self(c);
        if (len > self.limits.source_bytes) {
            JS_FreeCString(c, p);
            JS_ThrowRangeError(c, "String limit exceeded");
            return false;
        }
        out.assign(p, len);
        JS_FreeCString(c, p);
        return true;
    }
    static JSValue Find(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        std::string id;
        if (argc < 1 || !String(c, argv[0], id)) return JS_EXCEPTION;
        auto& self = Self(c);
        for (std::size_t i = 1; i < self.nodes.size(); ++i) {
            if (!self.alive[i] || self.nodes[i].kind != NodeKind::Element) continue;
            const auto it = self.nodes[i].attributes.find("id");
            if (it != self.nodes[i].attributes.end() && it->second == id)
                return JS_NewInt32(c, static_cast<int>(i));
        }
        return JS_NewInt32(c, 0);
    }
    static JSValue Check(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        std::size_t i = 0;
        return Self(c).Handle(c, argc, argv, i) ? JS_UNDEFINED : JS_EXCEPTION;
    }
    static JSValue Text(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto& self = Self(c);
        std::size_t i = 0;
        if (!self.Handle(c, argc, argv, i)) return JS_EXCEPTION;
        std::string result;
        std::vector<std::size_t> pending{i};
        while (!pending.empty()) {
            const auto n = pending.back(); pending.pop_back();
            const auto& node = self.nodes[n];
            if (node.kind == NodeKind::Text) {
                if (node.text.size() > self.limits.source_bytes - result.size())
                    return JS_ThrowRangeError(c, "Text limit exceeded");
                result += node.text;
            } else {
                pending.insert(pending.end(), node.children.rbegin(), node.children.rend());
            }
        }
        return JS_NewStringLen(c, result.data(), result.size());
    }
    static JSValue SetText(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto& self = Self(c);
        std::size_t i = 0;
        std::string value;
        if (!self.Handle(c, argc, argv, i)) return JS_EXCEPTION;
        if (argc < 2 || !String(c, argv[1], value)) return JS_EXCEPTION;
        if (!value.empty() && self.nodes.size() >= self.limits.nodes)
            return JS_ThrowRangeError(c, "Node limit exceeded");
        if (value.size() > self.mutation_bytes_left)
            return JS_ThrowRangeError(c, "DOM mutation budget exceeded");
        self.mutation_bytes_left -= value.size();
        std::vector<std::size_t> pending = self.nodes[i].children;
        self.nodes[i].children.clear();
        while (!pending.empty()) {
            const auto n = pending.back(); pending.pop_back();
            self.alive[n] = false;
            pending.insert(pending.end(), self.nodes[n].children.begin(), self.nodes[n].children.end());
        }
        if (!value.empty()) {
            const auto n = self.nodes.size();
            self.nodes.push_back(Node{NodeKind::Text, "#text", std::move(value), {}, {}, i});
            self.alive.push_back(true);
            self.nodes[i].children.push_back(n);
        }
        return JS_UNDEFINED;
    }
    static JSValue Attr(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto& self = Self(c);
        std::size_t i = 0;
        std::string key;
        if (!self.Handle(c, argc, argv, i)) return JS_EXCEPTION;
        if (argc < 2 || !String(c, argv[1], key)) return JS_EXCEPTION;
        if (!AllowedAttribute(key)) return JS_ThrowTypeError(c, "Attribute not allowed");
        const auto it = self.nodes[i].attributes.find(key);
        if (it == self.nodes[i].attributes.end()) return JS_NULL;
        return JS_NewStringLen(c, it->second.data(), it->second.size());
    }
    static JSValue SetAttr(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto& self = Self(c);
        std::size_t i = 0;
        std::string key, value;
        if (!self.Handle(c, argc, argv, i)) return JS_EXCEPTION;
        if (argc < 3 || !String(c, argv[1], key) || !String(c, argv[2], value)) return JS_EXCEPTION;
        if (!AllowedAttribute(key)) return JS_ThrowTypeError(c, "Attribute not allowed");
        if (value.size() > self.mutation_bytes_left)
            return JS_ThrowRangeError(c, "DOM mutation budget exceeded");
        self.mutation_bytes_left -= value.size();
        self.nodes[i].attributes[key] = std::move(value);
        return JS_UNDEFINED;
    }
    std::string Exception(JSContext* c) {
        JSValue ex = JS_GetException(c);
        const char* msg = JS_ToCString(c, ex);
        std::string result = msg ? std::string(msg).substr(0, 1024) : "JavaScript exception";
        if (msg) JS_FreeCString(c, msg);
        JS_FreeValue(c, ex);
        return result;
    }
    Result Jobs() {
        std::size_t count = 0;
        while (JS_IsJobPending(rt)) {
            if (++count > limits.jobs) return {false, "Microtask limit exceeded"};
            JSContext* job = nullptr;
            if (JS_ExecutePendingJob(rt, &job) < 0) return {false, Exception(job ? job : ctx)};
        }
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue check = JS_GetPropertyStr(ctx, global, "__obCheckJobs");
        JSValue result = JS_Call(ctx, check, global, 0, nullptr);
        JS_FreeValue(ctx, check); JS_FreeValue(ctx, global);
        if (JS_IsException(result)) return {false, Exception(ctx)};
        JS_FreeValue(ctx, result);
        return {true, {}};
    }
    Result Eval(const std::string& script, bool jobs = true) {
        if (script.size() > limits.source_bytes) return {false, "Script size limit exceeded"};
        JSValue value = JS_Eval(ctx, script.data(), script.size(), "local-experiment.js", JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(value)) return {false, Exception(ctx)};
        JS_FreeValue(ctx, value);
        return jobs ? Jobs() : Result{true, {}};
    }
    ~Impl() {
        if (ctx) JS_FreeContext(ctx);
        if (rt) JS_FreeRuntime(rt);
    }
};

Document::Document(const std::string& html, Limits limits) : impl_(std::make_unique<Impl>()) {
    auto& s = *impl_;
    s.limits = limits;
    s.mutation_bytes_left = limits.source_bytes;
    if (!limits.memory_bytes || !limits.stack_bytes || !limits.source_bytes || !limits.nodes ||
        !limits.jobs || !limits.budget_ms || limits.nodes > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        html.size() > limits.source_bytes)
        throw std::invalid_argument("Invalid limits or oversized document");
    s.nodes = experimental_renderer::ParseHtml(html);
    if (s.nodes.size() > limits.nodes) throw std::invalid_argument("Document node limit exceeded");
    for (std::size_t i = 1; i < s.nodes.size(); ++i) {
        std::size_t p = i, depth = 0;
        while (p != 0) {
            if (p >= s.nodes.size() || ++depth > 128) throw std::invalid_argument("Document depth limit exceeded");
            p = s.nodes[p].parent;
        }
    }
    s.alive.assign(s.nodes.size(), true);
    s.rt = JS_NewRuntime();
    if (!s.rt) throw std::runtime_error("Cannot create JavaScript runtime");
    JS_SetMemoryLimit(s.rt, limits.memory_bytes);
    JS_SetMaxStackSize(s.rt, limits.stack_bytes);
    JS_SetInterruptHandler(s.rt, Impl::Interrupt, &s);
    s.ctx = JS_NewContext(s.rt);
    if (!s.ctx) throw std::runtime_error("Cannot create JavaScript context");
    JS_SetContextOpaque(s.ctx, &s);
    JSValue global = JS_GetGlobalObject(s.ctx);
    JSValue native = JS_NewObject(s.ctx);
    JS_SetPropertyStr(s.ctx, native, "find", JS_NewCFunction(s.ctx, Impl::Find, "find", 1));
    JS_SetPropertyStr(s.ctx, native, "check", JS_NewCFunction(s.ctx, Impl::Check, "check", 1));
    JS_SetPropertyStr(s.ctx, native, "text", JS_NewCFunction(s.ctx, Impl::Text, "text", 1));
    JS_SetPropertyStr(s.ctx, native, "setText", JS_NewCFunction(s.ctx, Impl::SetText, "setText", 2));
    JS_SetPropertyStr(s.ctx, native, "attr", JS_NewCFunction(s.ctx, Impl::Attr, "attr", 2));
    JS_SetPropertyStr(s.ctx, native, "setAttr", JS_NewCFunction(s.ctx, Impl::SetAttr, "setAttr", 3));
    JS_SetPropertyStr(s.ctx, global, "__obNative", native);
    JS_FreeValue(s.ctx, global);
    s.Start();
    JSValue bootstrap = JS_Eval(s.ctx, Bootstrap, std::char_traits<char>::length(Bootstrap),
                                 "bootstrap.js", JS_EVAL_TYPE_GLOBAL);
    const auto result = JS_IsException(bootstrap) ? Result{false, s.Exception(s.ctx)} : s.Jobs();
    JS_FreeValue(s.ctx, bootstrap);
    if (!result.ok) throw std::runtime_error("Runtime initialization failed: " + result.error);
}

Document::~Document() = default;
Result Document::Run(const std::string& script) {
    if (impl_->limits.cancelled && impl_->limits.cancelled->load()) return {false, "Cancelled"};
    impl_->Start();
    return impl_->Eval(script);
}
Result Document::Click(const std::string& id) {
    // Encode as a JS string literal without evaluating caller-controlled source.
    auto& s = *impl_;
    if (s.limits.cancelled && s.limits.cancelled->load()) return {false, "Cancelled"};
    s.Start();
    if (id.size() > s.limits.source_bytes) return {false, "Element ID limit exceeded"};
    JSValue global = JS_GetGlobalObject(s.ctx);
    JSValue fn = JS_GetPropertyStr(s.ctx, global, "__obClick");
    JSValue arg = JS_NewStringLen(s.ctx, id.data(), id.size());
    JSValue result = JS_Call(s.ctx, fn, global, 1, &arg);
    JS_FreeValue(s.ctx, arg); JS_FreeValue(s.ctx, fn); JS_FreeValue(s.ctx, global);
    if (JS_IsException(result)) return {false, s.Exception(s.ctx)};
    JS_FreeValue(s.ctx, result);
    return s.Jobs();
}
Result Document::Drain() {
    auto& s = *impl_;
    if (s.limits.cancelled && s.limits.cancelled->load()) return {false, "Cancelled"};
    s.Start();
    auto result = s.Jobs();
    if (!result.ok) return result;
    for (std::size_t i = 0; i < s.limits.jobs; ++i) {
        JSValue step = JS_Eval(s.ctx, "__obStep()", 10, "timer.js", JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(step)) return {false, s.Exception(s.ctx)};
        const bool ran = JS_ToBool(s.ctx, step) > 0;
        JS_FreeValue(s.ctx, step);
        if (!ran) return {true, {}};
        result = s.Jobs();
        if (!result.ok) return result;
    }
    return {false, "Timer task limit exceeded"};
}

std::string Document::Html() const {
    const auto& s = *impl_;
    std::string out;
    // Iterative traversal avoids native recursion on untrusted input.
    std::vector<std::pair<std::size_t, bool>> pending{{0, false}};
    while (!pending.empty()) {
        const auto [i, closing] = pending.back(); pending.pop_back();
        const auto& n = s.nodes[i];
        if (closing) { out += "</" + n.name + ">"; continue; }
        if (n.kind == NodeKind::Text) {
            out += (i && s.nodes[n.parent].name == "style") ? n.text : Escape(n.text, false);
            continue;
        }
        if (i) {
            out += "<" + n.name;
            std::vector<std::pair<std::string, std::string>> attrs(n.attributes.begin(), n.attributes.end());
            std::sort(attrs.begin(), attrs.end());
            for (const auto& [key, value] : attrs) out += " " + key + "=\"" + Escape(value, true) + "\"";
            out += ">";
            if (VoidElement(n.name)) continue;
            pending.emplace_back(i, true);
        }
        for (auto it = n.children.rbegin(); it != n.children.rend(); ++it) pending.emplace_back(*it, false);
    }
    return out;
}
experimental_renderer::RenderResult Document::Render(int width, int height) const {
    return experimental_renderer::RenderHtml(Html(), width, height);
}
}  // namespace openbrowser::experimental_runtime
