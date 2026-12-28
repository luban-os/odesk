// The desktop's own words to its person: what an agent asks for, said so that one can decide by it. A fact is the
// desktop's to say; an agent's reason is quoted as the agent's.
module odesk.agent;

import std;
import mlibs.json;
import openas;
import odesk.client;
import odesk.core;

namespace odesk::agent {

namespace {

struct Asks { std::string_view operation, text; };    // `{window}`, `{program}`, … : a parameter of the request, by its name where it has one
struct Tongue {
    std::string_view      begins;                     // of a locale
    Phrases               phrases;
    std::string_view      quote, says, irreversible, external, reversible, saw;
    std::array<Asks, 16>   asks;
};
const std::array<Tongue, 2>& tongues() {
    static const std::array<Tongue, 2> all{{
        {"zh", {.stops = "停止 Agent", .goes_on = "让 Agent 继续", .asks = "{} 请求", .yes = "允许这一次", .no = "不允许"}, "「{}」", "{0} 的理由：{1}", "做了之后不能撤回。", "它做了什么，桌面不知道，也不能撤回。", "做了之后可以撤回。", "{0} 看了你指着的东西：{1}",
         {{{"desktop.close", "关闭窗口 {window}"}, {"desktop.dismiss", "让程序 {program} 离开，连同它的窗口"}, {"desktop.input", "像你的手一样操作 {window}：{does}"}, {"desktop.move", "把窗口 {window} 移到工作区 {workspace}"},
           {"desktop.focus", "把窗口 {window} 放到前面"}, {"desktop.place", "把窗口 {window} 放到 {at}"}, {"desktop.stand", "窗口 {window} 改为 {as}"}, {"desktop.show", "显示工作区 {workspace}"}, {"desktop.workspace", "更改工作区 {workspace}：{name} {rule}"}, {"desktop.overview", "显示整个平面"}, {"desktop.appearance", "更改明暗"}, {"desktop.stop", "停止所有 Agent"}, {"desktop.go_on", "让 Agent 继续"}, {"desktop.pointed", "看你指着的东西：{why}"}, {"desktop.look_at", "请你看：{why}"}, {"desktop.looked", "收起请你看的一处"}}}},
        {"", {}, "“{}”", "{0} says why: {1}", "Once done it cannot be taken back.", "What it does is not known to the desktop, and cannot be taken back.", "It can be taken back.", "{0} looked at what you point at: {1}",
         {{{"desktop.close", "Close the window {window}"}, {"desktop.dismiss", "Let the program {program} go, and its windows with it"}, {"desktop.input", "Use {window} as your hand would: {does}"}, {"desktop.move", "Move the window {window} to workspace {workspace}"},
           {"desktop.focus", "Bring the window {window} to the front"}, {"desktop.place", "Put the window {window} at {at}"}, {"desktop.stand", "Have the window {window} {as}"}, {"desktop.show", "Show workspace {workspace}"}, {"desktop.workspace", "Change workspace {workspace}: {name} {rule}"}, {"desktop.overview", "Show the whole plane"}, {"desktop.appearance", "Change between light and dark"}, {"desktop.stop", "Stop every agent"}, {"desktop.go_on", "Let the agents go on"}, {"desktop.pointed", "Look at what you point at: {why}"}, {"desktop.look_at", "Ask you to look: {why}"}, {"desktop.looked", "Put away what you were asked to look at"}}}},
    }};
    return all;
}
const Tongue& tongue_of(std::string_view locale) {
    return *std::ranges::find_if(tongues(), [&](const Tongue& each) { return locale.starts_with(each.begins); });
}
std::string said(std::string_view text, const auto&... what) { return std::vformat(text, std::make_format_args(what...)); }
std::string shortened(std::string text) {
    if (text.size() <= 300) return text;
    auto cut = std::size_t{300};
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xc0) == 0x80) --cut;
    return text.substr(0, cut) + " …";
}

}  // namespace

const Phrases& phrases_in(std::string_view locale) { return tongue_of(locale).phrases; }

std::string words_of_look(std::string_view who, std::string_view why, std::string_view locale) { return shortened(said(tongue_of(locale).saw, who, why)); }

std::optional<std::string> words_of(std::string_view operation, std::string_view request, const Facts& facts, std::string_view locale) {
    const auto& tongue = tongue_of(locale);
    const auto  known = std::ranges::find(tongue.asks, operation, &Asks::operation);
    if (known == tongue.asks.end()) return std::nullopt;
    const auto  asked = mlibs::json::Document::parse(std::string(request), "request");
    const auto  named = [&](std::string_view key) -> std::string {
        const auto value = asked ? asked->root()[key] : mlibs::json::Node{};
        if (!value) return key == "window" ? said(tongue.quote, "…") : std::string{};
        const auto number = value.integer();
        if (key == "window" && number)
            if (const auto it = std::ranges::find(facts.windows, static_cast<WindowId>(*number), &Facts::Window::id); it != facts.windows.end()) return said(tongue.quote, it->title);
        if (key == "program" && number)
            if (const auto it = std::ranges::find(facts.programs, static_cast<std::uint64_t>(*number), &Facts::Program::run); it != facts.programs.end()) return said(tongue.quote, it->name);
        return shortened(value.text() ? std::string(*value.text()) : value.dump());
    };
    std::string out;
    for (std::size_t at = 0; at < known->text.size();) {
        const auto opens = known->text.find('{', at), ends = known->text.find('}', at);
        out += known->text.substr(at, opens == known->text.npos ? opens : opens - at);
        if (opens == known->text.npos) break;
        out += named(known->text.substr(opens + 1, ends - opens - 1)), at = ends + 1;
    }
    return out;
}

Question question_of(const meng::agent::Approval& asked, const Facts& facts, std::string_view locale) {
    const auto& tongue = tongue_of(locale);
    // What it has no words for, another subject's, is said as it was asked.
    Question out{.number = 0, .who = asked.actor.name, .what = words_of(asked.operation, asked.request, facts, locale).value_or(std::format("{} {}", asked.operation, shortened(asked.request))), .why = {}, .choices = {}};
    out.why = std::string(asked.effect == openas::Effect::external ? tongue.external : asked.effect == openas::Effect::irreversible ? tongue.irreversible : tongue.reversible);
    const auto request = mlibs::json::Document::parse(asked.request, "request");
    if (const auto intent = request ? request->root()["intent"].text().value_or("") : std::string{}; !intent.empty()) out.why += "\n" + said(tongue.says, asked.actor.name, shortened(std::string(intent)));
    return out;
}

}  // namespace odesk::agent
