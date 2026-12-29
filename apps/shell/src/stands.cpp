module odesk.shell;

import std;
import mlibs.quote;
import omui.core;

namespace odesk::shell {

namespace {

using omui::Value;

std::int64_t number_in(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one ? std::llround(one->as_double()) : 0;
}
std::string text_in(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one ? std::string(one->as_string()) : std::string{};
}
bool holds(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one && one->as_bool();
}
std::span<const Value> list_in(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one && one->list() ? std::span<const Value>(*one->list()) : std::span<const Value>{};
}
// A window by its program and which of the program's it is: its number is this run's alone.
struct Which {
    std::string program;
    std::size_t nth { 0 };
    auto operator<=>(const Which&) const = default;
};
void each_window(const Value& of, auto&& tell) {
    std::map<std::string, std::size_t> seen;
    for (const auto& window : list_in(of, "windows")) {
        const auto program = text_in(window, "program");
        tell(Which{program, seen[program]++}, window);
    }
}
std::string rect_of(const Value& window) {
    std::string out = "[";
    for (const auto& each : list_in(window, "at")) out += std::format("{}{}", out.size() > 1 ? "," : "", std::llround(each.as_double()));
    return out + "]";
}

}  // namespace

std::string stands_of(const Value& state) {
    std::string out = std::format("{{\n  \"dark\": {},\n  \"workspaces\": [", holds(state, "dark"));
    bool first = true;
    for (const auto& each : list_in(state, "workspaces"))
        out += std::format("{}\n    {{ \"workspace\": {}, \"name\": {}, \"rule\": {} }}", std::exchange(first, false) ? "" : ",", number_in(each, "workspace"), mlibs::quote::json(text_in(each, "name")), mlibs::quote::json(text_in(each, "rule")));
    out += first ? "],\n  \"windows\": [" : "\n  ],\n  \"windows\": [";
    first = true;
    each_window(state, [&](const Which& which, const Value& window) {
        const auto workspace = number_in(window, "workspace");
        out += std::format("{}\n    {{ \"program\": {}, \"nth\": {}, \"workspace\": {}, \"as\": {}{} }}", std::exchange(first, false) ? "" : ",", mlibs::quote::json(which.program), which.nth, workspace, mlibs::quote::json(text_in(window, "as")),
                           workspace ? std::string{} : std::format(", \"at\": {}", rect_of(window)));    // a workspace's rule says where its windows are
    });
    return out + (first ? "]\n}\n" : "\n  ]\n}\n");
}

std::expected<std::vector<std::string>, std::string> requests_for(std::string_view stands, const Value& state) {
    const auto wanted = omui::parse_json(stands);
    if (!wanted || !wanted->map()) return std::unexpected(std::format("{} does not read: the desktop stands as it did", kStands));
    std::vector<std::string> out;
    if (wanted->get("dark") && holds(*wanted, "dark") != holds(state, "dark")) out.push_back(std::format(R"({{"op":"desktop.appearance","dark":{}}})", holds(*wanted, "dark")));
    for (const auto& each : list_in(*wanted, "workspaces")) {
        const auto number = number_in(each, "workspace");
        const auto all = list_in(state, "workspaces");
        const auto now = std::ranges::find_if(all, [&](const Value& one) { return number_in(one, "workspace") == number; });
        const auto name = text_in(each, "name"), rule = text_in(each, "rule");
        if (now == all.end() || (text_in(*now, "name") == name && text_in(*now, "rule") == rule)) continue;
        out.push_back(std::format(R"({{"op":"desktop.workspace","workspace":{},"name":{},"rule":{}}})", number, mlibs::quote::json(name), mlibs::quote::json(rule)));
    }
    std::map<Which, const Value*> now;
    each_window(state, [&](const Which& which, const Value& window) { now.emplace(which, &window); });
    for (const auto& each : list_in(*wanted, "windows")) {
        const auto found = now.find(Which{text_in(each, "program"), static_cast<std::size_t>(std::max<std::int64_t>(0, number_in(each, "nth")))});
        if (found == now.end()) continue;
        const Value& window = *found->second;
        const auto   number = number_in(window, "window"), workspace = number_in(each, "workspace");
        const auto   as = text_in(each, "as");
        if (number_in(window, "workspace") != workspace) out.push_back(std::format(R"({{"op":"desktop.move","window":{},"workspace":{}}})", number, workspace));
        if (!as.empty() && text_in(window, "as") != as) out.push_back(std::format(R"({{"op":"desktop.stand","window":{},"as":{}}})", number, mlibs::quote::json(as)));
        if (workspace == 0 && as == "placed" && list_in(each, "at").size() == 4 && rect_of(window) != rect_of(each)) out.push_back(std::format(R"({{"op":"desktop.place","window":{},"at":{}}})", number, rect_of(each)));
    }
    return out;
}

}  // namespace odesk::shell
