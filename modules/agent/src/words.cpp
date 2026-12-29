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
struct Hand { std::string_view points, drags, scrolls, presses, more, keys, writes, left, right, middle, between; };    // what is done as by a hand, step by step
struct Tongue {
    std::string_view      begins;                     // of a locale
    Phrases               phrases;
    std::string_view      quote, says, irreversible, external, reversible, saw, ends, allowed, refused, installs, signed_by, no_application;
    std::string_view      within;                     // a request of a program's own: which program, what it says of it
    std::string_view      gives, takes, goes, ends_so, days, hours, no, yes, leaves, keeps, takes_it;    // a grant asked about
    Hand                  hand;
    std::vector<Asks>     asks;                       // the desktop's operations, and those of its interface
};
const std::array<Tongue, 2>& tongues() {
    static const std::array<Tongue, 2> all{{
        {"zh", {.stops = "停止 Agent", .goes_on = "让 Agent 继续", .asks = "{} 请求", .yes = "允许这一次", .no = "不允许"}, "「{}」", "{0} 的理由：{1}", "做了之后不能撤回。", "它做了什么，桌面不知道，也不能撤回。", "做了之后可以撤回。", "{0} 看了你指着的东西：{1}", "「{0}」意外退出了", "允许了 {0}：{1}", "没有允许 {0}：{1}", "安装应用 {0} {1}", "签名者 {0}", "它不是可以安装的应用：{0}",
         "在{0}里：{1}",
         "允许 {0} 以后不问就做：{1}", "收回 {0} 的允许：{1}", "让 {0} 不问就能做到 {1}", "{0}不用就结束，最长 {1}。", "{0} 天", "{0} 小时", "不允许", "允许", "允许，以后这类由 {0} 决定", "留着", "收回",
         {.points = "指到 ({0}, {1})", .drags = "拖到 ({0}, {1})", .scrolls = "滚动 ({0}, {1})", .presses = "按{0}", .more = "按{0} {1} 次", .keys = "按 {0}", .writes = "写入{0}", .left = "左键", .right = "右键", .middle = "中键", .between = "，"},
         {
             {"desktop.close", "关闭窗口{window}"},
             {"desktop.dismiss", "让程序{program}离开，连同它的窗口"},
             {"desktop.input", "用它自己的指针和键盘操作{window}：{does}"},
             {"desktop.move", "把窗口{window}移到工作区 {workspace}"},
             {"desktop.focus", "把窗口{window}放到前面"},
             {"desktop.place", "把窗口{window}放到 {at}"},
             {"desktop.stand", "窗口{window}改为 {as}"},
             {"desktop.show", "显示工作区 {workspace}"},
             {"desktop.screen", "改变第 {screen} 块屏幕的位置"},
             {"desktop.workspace", "更改工作区 {workspace}：{name} {rule}"},
             {"desktop.overview", "显示整个平面"},
             {"desktop.appearance", "更改明暗"},
             {"desktop.stop", "停止所有 Agent"},
             {"desktop.go_on", "让 Agent 继续"},
             {"desktop.pointed", "看你指着的东西：{why}"},
             {"desktop.look_at", "请你看：{why}"},
             {"desktop.looked", "收起请你看的一处"},
             {"desktop.level", "让 {agent} 不问你就能做到 {level}"},
             {"desktop.grant", "允许：{grant}"},
             {"desktop.take_back", "收回第 {number} 项允许"},
             {"desktop.start", "启动 {name}"},
             {"desktop.install", "安装应用 {file}"},
             {"desktop.previous", "把应用 {name} 换回上一版"},
             {"desktop.uninstall", "删去应用 {name}"},
             {"plugin.edit", "改桌面的界面：{parts}"},
             {"plugin.disable", "不再显示界面里的 {name}"},
             {"plugin.enable", "显示界面里的 {name}"},
             {"plugin.history.revert", "把桌面换回 {to} 时的样子"},
             {"plugin.history.switch", "把桌面换成 {to} 的样子"},
             {"plugin.history.merge", "把 {from} 的改动并入桌面"},
         }},
        {"", {}, "“{}”", "{0} says why: {1}", "Once done it cannot be taken back.", "What it does is not known to the desktop, and cannot be taken back.", "It can be taken back.", "{0} looked at what you point at: {1}", "“{0}” ended unexpectedly", "Allowed {0}: {1}", "Did not allow {0}: {1}", "Install the application {0} {1}", "Signed by {0}", "It is no application that can be installed: {0}",
         "In {0}: {1}",
         "Let {0} do unasked from now on: {1}", "Take back what {0} may: {1}", "Let {0} do unasked: {1}", "It ends when it is not used for {0}, and after {1} at the longest.", "{0} days", "{0} hours", "Refuse", "Allow", "Allow, and {0} decides about this kind", "Keep it", "Take it back",
         {.points = "point at ({0}, {1})", .drags = "drag to ({0}, {1})", .scrolls = "scroll by ({0}, {1})", .presses = "press the {0} button", .more = "press the {0} button {1} times", .keys = "press {0}", .writes = "write {0}", .left = "left", .right = "right", .middle = "middle", .between = ", "},
         {
             {"desktop.close", "Close the window {window}"},
             {"desktop.dismiss", "Let the program {program} go, and its windows with it"},
             {"desktop.input", "Work in {window} with its own pointer and keyboard: {does}"},
             {"desktop.move", "Move the window {window} to workspace {workspace}"},
             {"desktop.focus", "Bring the window {window} to the front"},
             {"desktop.place", "Put the window {window} at {at}"},
             {"desktop.stand", "Have the window {window} {as}"},
             {"desktop.show", "Show workspace {workspace}"},
             {"desktop.screen", "Put screen {screen} elsewhere beside the others"},
             {"desktop.workspace", "Change workspace {workspace}: {name} {rule}"},
             {"desktop.overview", "Show the whole plane"},
             {"desktop.appearance", "Change between light and dark"},
             {"desktop.stop", "Stop every agent"},
             {"desktop.go_on", "Let the agents go on"},
             {"desktop.pointed", "Look at what you point at: {why}"},
             {"desktop.look_at", "Ask you to look: {why}"},
             {"desktop.looked", "Put away what you were asked to look at"},
             {"desktop.level", "Let {agent} do unasked: {level}"},
             {"desktop.grant", "Allow: {grant}"},
             {"desktop.take_back", "Take back the grant {number}"},
             {"desktop.start", "Start {name}"},
             {"desktop.install", "Install the application {file}"},
             {"desktop.previous", "Put the version before of {name} back"},
             {"desktop.uninstall", "Take the application {name} away"},
             {"plugin.edit", "Change the desktop's interface: {parts}"},
             {"plugin.disable", "Take {name} out of the desktop's interface"},
             {"plugin.enable", "Put {name} into the desktop's interface"},
             {"plugin.history.revert", "Have the desktop as it was at {to}"},
             {"plugin.history.switch", "Have the desktop as it is on {to}"},
             {"plugin.history.merge", "Take what was changed on {from} into the desktop"},
         }},
    }};
    return all;
}
const Tongue& tongue_of(std::string_view locale) {
    return *std::ranges::find_if(tongues(), [&](const Tongue& each) { return locale.starts_with(each.begins); });
}
std::string said(std::string_view text, const auto&... what) { return std::vformat(text, std::make_format_args(what...)); }
// Another's words among the desktop's: one line, in the order it is written; no sign that breaks a line or turns its direction
// (U+202A to U+202E, U+2066 to U+2069) has any effect there.
std::string plain(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size(); ++at) {
        const auto rest = text.substr(at);
        const bool turns = rest.size() > 2 && ((rest.starts_with("\xe2\x80") && rest[2] >= '\xaa' && rest[2] <= '\xae') || (rest.starts_with("\xe2\x81") && rest[2] >= '\xa6' && rest[2] <= '\xa9'));
        if (turns) at += 2;
        else out += static_cast<unsigned char>(text[at]) < 0x20 || text[at] == 0x7f ? ' ' : text[at];
    }
    return out;
}
std::string shortened(std::string_view text, std::size_t most = 300) {
    auto out = plain(text);
    if (out.size() <= most) return out;
    while (most > 0 && (static_cast<unsigned char>(out[most]) & 0xc0) == 0x80) --most;
    return out.substr(0, most) + " …";
}
constexpr std::size_t kName = 80;                         // of a title: it says which one, and is a program's own
constexpr std::size_t kReadWhole = 1000;                  // a question a person reads whole, bytes

// What is done as by a hand (`does` of `desktop.input`), each step in words.
std::string steps_of(const mlibs::json::Node& does, const Tongue& tongue) {
    std::string out;
    for (const auto& one : does.items()) {
        const auto  two = [&](std::string_view text, std::string_view name) {
            const auto number = [&](std::size_t at) { return std::format("{:.6g}", one[name][at].number().value_or(0)); };
            return said(text, number(0), number(1));
        };
        const auto& hand = tongue.hand;
        std::string step;
        if (one["drag"]) step = two(hand.drags, "drag");
        else if (one["point"]) step = two(hand.points, "point");
        else if (one["scroll"]) step = two(hand.scrolls, "scroll");
        else if (const auto button = one["press"].text()) {
            const auto of = *button == "right" ? hand.right : *button == "middle" ? hand.middle : hand.left;
            const auto times = one["times"].integer().value_or(1);
            step = times > 1 ? said(hand.more, of, times) : said(hand.presses, of);
        } else if (const auto key = one["key"].text()) step = said(hand.keys, plain(*key));
        else if (const auto text = one["text"].text()) step = said(hand.writes, said(tongue.quote, plain(*text)));
        else step = plain(one.dump());
        out += (out.empty() ? std::string{} : std::string(hand.between)) + step;
    }
    return out;
}

// What an edit of the interface is of: its parts, not their files (`bar, find`).
std::string parts_of(const mlibs::json::Node& edit) {
    std::vector<std::string> paths{std::string(edit["path"].text().value_or(""))}, parts;
    for (const auto& [path, text] : edit["files"].members()) paths.push_back(path);
    for (const auto& path : paths)
        if (const auto part = path.substr(0, path.find('/')); !part.empty() && !std::ranges::contains(parts, part)) parts.push_back(part);
    return shortened(parts | std::views::join_with(std::string_view(", ")) | std::ranges::to<std::string>());
}

}  // namespace

const Phrases& phrases_in(std::string_view locale) { return tongue_of(locale).phrases; }

std::string words_of_end(std::string_view program, std::string_view locale) { return said(tongue_of(locale).ends, shortened(program, kName)); }
std::string words_of_answer(bool yes, std::string_view who, std::string_view what, std::string_view locale) { return said(yes ? tongue_of(locale).allowed : tongue_of(locale).refused, who, what); }
std::string words_of_look(std::string_view who, std::string_view why, std::string_view locale) { return shortened(said(tongue_of(locale).saw, who, why)); }

std::optional<std::string> words_of(std::string_view operation, std::string_view request, const Facts& facts, std::string_view locale, bool whole) {
    const auto& tongue = tongue_of(locale);
    const auto  known = std::ranges::find(tongue.asks, operation, &Asks::operation);
    if (known == tongue.asks.end()) return std::nullopt;
    const auto  asked = mlibs::json::Document::parse(std::string(request), "request");
    const auto  named = [&](std::string_view key) -> std::string {
        if (key == "parts") return asked ? parts_of(asked->root()) : std::string{};
        const auto value = asked ? asked->root()[key] : mlibs::json::Node{};
        if (!value) return key == "window" ? said(tongue.quote, "…") : std::string{};
        if (key == "does") return whole ? steps_of(value, tongue) : shortened(steps_of(value, tongue));
        const auto number = value.integer();
        if (key == "window" && number)
            if (const auto it = std::ranges::find(facts.windows, static_cast<WindowId>(*number), &Facts::Window::id); it != facts.windows.end()) return said(tongue.quote, shortened(it->title, kName));
        if (key == "program" && number)
            if (const auto it = std::ranges::find(facts.programs, static_cast<std::uint64_t>(*number), &Facts::Program::run); it != facts.programs.end()) return said(tongue.quote, shortened(it->name, kName));
        const auto text = value.text() ? std::string(*value.text()) : value.dump();
        return whole ? plain(text) : shortened(text);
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

namespace {

// A request of a program's own, by what the program says of it (the approval's basis, `name: what it says`) and what it is given;
// of the desktop's interface, in the desktop's. None: it is something else.
std::optional<std::string> words_within(const meng::agent::Approval& asked, const Facts& facts, std::string_view locale) {
    if (asked.operation != "desktop.request") return std::nullopt;
    const auto& tongue = tongue_of(locale);
    const auto  request = mlibs::json::Document::parse(asked.request, "request");
    if (!request) return std::nullopt;
    const auto says = request->root()["says"];
    if (!request->root()["window"])
        if (auto of_interface = words_of(says["op"].text().value_or(""), says.dump(), facts, locale, true)) return of_interface;
    const auto cut = asked.basis.find(": ");
    auto       name = asked.basis.substr(0, cut);
    if (const auto number = request->root()["window"].integer())
        if (const auto it = std::ranges::find(facts.windows, static_cast<WindowId>(*number), &Facts::Window::id); it != facts.windows.end()) name = it->title;
    auto out = said(tongue.within, said(tongue.quote, shortened(name, kName)), shortened(cut == asked.basis.npos || cut + 2 >= asked.basis.size() ? says["op"].text().value_or("") : std::string_view(asked.basis).substr(cut + 2)));
    char between = '\n';
    for (const auto& [key, value] : says.members())
        if (key != "op" && key != "why") out += std::format("{}{}: {}", std::exchange(between, ' '), plain(key), plain(value.text() ? std::string(*value.text()) : value.dump()));
    return out;
}

}  // namespace

Question question_of(const meng::agent::Approval& asked, const Facts& facts, std::string_view locale) {
    const auto& tongue = tongue_of(locale);
    // What it has no words for, another subject's, is said as it was asked.
    Question out{.number = 0, .who = asked.actor.name, .what = words_within(asked, facts, locale).or_else([&] { return words_of(asked.operation, asked.request, facts, locale, true); }).value_or(std::format("{} {}", asked.operation, plain(asked.request))), .why = {}, .choices = {}};
    out.why = std::string(asked.effect == openas::Effect::external ? tongue.external : asked.effect == openas::Effect::irreversible ? tongue.irreversible : tongue.reversible);
    const auto request = mlibs::json::Document::parse(asked.request, "request");
    if (const auto intent = !request ? std::string{} : std::string(request->root()["intent"].text().value_or(std::string(request->root()["says"]["why"].text().value_or("")))); !intent.empty()) out.why += "\n" + said(tongue.says, asked.actor.name, shortened(intent));
    return out;
}

GrantQuestion question_of(const openas::Grant& grant, std::string_view by, std::string_view why, const Oversight::Terms& terms, bool takes_back, bool leaves, std::string_view locale) {
    const auto& tongue = tongue_of(locale);
    std::string what;
    for (const auto& verb : grant.scope) what += (what.empty() ? "" : ", ") + (verb == "*" ? std::string(openas::name(grant.effect)) : verb);
    for (const auto& place : grant.places) what += " " + place;
    const auto lasts = [&](std::chrono::seconds time) {
        const auto hours = std::chrono::duration_cast<std::chrono::hours>(time).count();
        return hours % 24 == 0 ? said(tongue.days, hours / 24) : said(tongue.hours, std::max<std::int64_t>(1, hours));
    };
    GrantQuestion out{.text = said(takes_back ? tongue.takes : tongue.gives, plain(grant.actor.name), plain(what)), .why = {}, .choices = {}};
    out.why = std::string(grant.effect == openas::Effect::external ? tongue.external : grant.effect == openas::Effect::irreversible ? tongue.irreversible : tongue.reversible);
    if (!takes_back) {
        auto most = terms.most;
        if (grant.until) most = std::min(most, std::chrono::duration_cast<std::chrono::seconds>(*grant.until - std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())));
        out.why += "\n" + said(tongue.ends_so, lasts(std::min(terms.unused, most)), lasts(most));
    }
    if (!why.empty()) out.why += "\n" + said(tongue.says, by, shortened(why));
    out.choices.emplace_back(takes_back ? tongue.keeps : tongue.no);
    if (leaves) out.choices.push_back(said(tongue.leaves, by));
    out.choices.emplace_back(takes_back ? tongue.takes_it : tongue.yes);
    return out;
}
GrantQuestion question_of_level(std::string_view agent, std::string_view level, std::string_view by, std::string_view locale) {
    (void)by;
    const auto& tongue = tongue_of(locale);
    return {.text = said(tongue.goes, plain(agent), level), .why = std::string(level == "open" ? tongue.external : tongue.reversible), .choices = {std::string(tongue.no), std::string(tongue.yes)}};
}

bool read_whole(const Question& question) { return question.what.size() <= kReadWhole; }

Question question_of(Question asked, const std::expected<Offered, std::string>& file, std::string_view locale) {
    const auto& tongue = tongue_of(locale);
    if (!file) return asked.why = said(tongue.no_application, shortened(file.error())) + "\n" + asked.why, asked;
    // The file's name stays beside: it is what was asked for.
    asked.why = std::format("{} · {}\n{}", asked.what, said(tongue.signed_by, file->publisher.substr(0, 16)), asked.why);
    asked.what = said(tongue.installs, file->name, file->version);
    return asked;
}

}  // namespace odesk::agent
