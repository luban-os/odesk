module odesk.agent;

import std;
import openas;
import mlibs.base64;
import mlibs.json;
import odesk.core;
import osal.headless;
import opensal.keys;

namespace odesk::agent {

namespace kernel = meng::agent;
namespace control = meng::agent::control;
using kernel::Answer;
using kernel::json_text;
using kernel::Request;
using Window = Facts::Window;

namespace {

// ── the facts as JSON ──

std::string number(double value) { return std::format("{}", std::round(value * 100) / 100); }
std::string rect(const layout::Rect& r) { return std::format("[{},{},{},{}]", number(r.x), number(r.y), number(r.width), number(r.height)); }
std::string listed(const auto& all, auto&& each) {
    std::string out = "[";
    for (const auto& one : all) out += (out.size() > 1 ? "," : "") + each(one);
    return out + "]";
}

std::string_view stands(const Window& w) { return w.put_away ? "put_away" : w.fullscreen ? "fullscreen" : w.maximized ? "maximized" : "placed"; }

std::string json(const Startable& one) {
    std::string out = std::format(R"({{"name":{},"title":{},"content":"title","summary":{})", json_text(one.name), json_text(one.title), json_text(one.summary));
    if (one.installed) out += std::format(R"(,"version":{},"before":{},"publisher":{})", json_text(one.version), one.before.empty() ? std::string("null") : json_text(one.before), json_text(one.publisher));
    return out + "}";
}
const Facts::Program* program_of(const Facts& facts, std::uint64_t run) {
    const auto found = std::ranges::find(facts.programs, run, &Facts::Program::run);
    return found == facts.programs.end() ? nullptr : &*found;
}

std::string json(const Facts& facts, const Window& w) {
    const auto* const program = program_of(facts, w.run);
    std::string out = std::format(R"({{"window":{},"title":{},"content":"title","program":{},"run":{},"workspace":{},"screen":{},"at":{},"as":"{}","shown":{},"focused":{}{})", w.id, json_text(w.title),
                                  json_text(program ? program->name : ""), w.run, w.workspace, w.screen, rect(w.at), stands(w), w.shown, w.focused, w.held ? R"(,"held":true)" : "");
    // What lies upon it, where there is anything: a dialog, a menu.
    if (w.surfaces.size() > 1)
        out += std::format(R"(,"upon":{})", listed(w.surfaces | std::views::drop(1), [](const Facts::Surface& s) {
            return std::format(R"({{"as":"{}","title":{},"content":"title","at":{},"focused":{}}})", s.as, json_text(s.title), rect(s.at), s.typed_to);
        }));
    return out + "}";
}

}  // namespace

std::string json(const Facts& facts) {
    // What a person has in front of them, by name: the workspace, and the window that is typed to.
    const auto        current = std::ranges::find(facts.workspaces, true, &Facts::Workspace::current);
    const auto        front = std::ranges::find(facts.windows, true, &Window::focused);
    const auto* const program = front == facts.windows.end() ? nullptr : program_of(facts, front->run);
    return std::format(R"({{"version":{},"view":"{}","screen":[{},{}],"screens":{},"camera":[{},{},{}],"current":{},"front":{},"trusted":{},"dark":{},"stopped":{},"waiting":{},"log":{},"remarks":{},"look_at":{},"participants":{},"workspaces":{},"windows":{},"programs":{},"places":{}}})", facts.version, facts.view, number(facts.screen.width), number(facts.screen.height),
                       listed(facts.screens, [](const Facts::Screen& s) {
                           return std::format(R"({{"screen":{},"name":{},"id":{},"at":{},"density":{},"refresh":{},"workspace":{}}})", s.number, json_text(s.name), json_text(s.id), rect(s.at), number(s.density), number(s.refresh), s.workspace);
                       }),
                       number(facts.camera.at.x),
                       number(facts.camera.at.y), number(facts.camera.zoom), current == facts.workspaces.end() ? 0 : current->id,
                       front == facts.windows.end() ? R"({"window":0,"title":"","program":""})"
                                                    : std::format(R"({{"window":{},"title":{},"content":"title","program":{}}})", front->id, json_text(front->title), json_text(program ? program->name : "")),
                       rect(facts.trusted), facts.dark, facts.stopped, facts.waiting, facts.log, facts.remarks,
                       listed(facts.look_at, [](const Facts::LookAt& l) {
                           return std::format(R"({{"number":{},"who":{},"why":{},"content":"reason","window":{},"at":{},"stays":{}}})", l.number, json_text(l.who), json_text(l.why), l.window, l.at ? rect(*l.at) : "null", l.stays);
                       }),
                       listed(facts.participants, [](const Facts::Participant& p) {
                           return std::format(R"({{"who":{},"at":[{},{}],"window":{},"does":{},"steps":{}}})", json_text(p.who), number(p.x), number(p.y), p.window, p.does.empty() ? "null" : json_text(p.does), p.acts);
                       }),
                       listed(facts.workspaces, [](const Facts::Workspace& w) {
                           return std::format(R"({{"workspace":{},"name":{},"rule":"{}","windows":{},"at":{},"current":{},"screen":{}}})", w.id, json_text(w.name), w.rule, w.windows, rect(w.at), w.current, w.screen);
                       }),
                       listed(facts.windows, [&](const Window& w) { return json(facts, w); }),
                       listed(facts.programs, [](const Facts::Program& p) {
                           return std::format(R"({{"run":{},"name":{},"actor":{},"confined":{}{}}})", p.run, json_text(p.name), json_text(p.actor), json_text(p.confined), p.speaks.empty() ? std::string() : std::format(R"(,"speaks":{})", json_text(p.speaks)));
                       }),
                       listed(facts.places, [](const Facts::Place& p) { return std::format(R"({{"name":{},"path":{},"actor":{},"position":{}}})", json_text(p.run.name), json_text(p.path), json_text(p.run.actor), json_text(p.run.position)); }));
}

namespace {

// ── a request's words ──

std::optional<std::vector<double>> numbers(const mlibs::json::Node& node, std::size_t count) {
    std::vector<double> out;
    for (std::size_t i = 0; i < node.size(); ++i)
        if (const auto one = node[i].number(); one && std::isfinite(*one)) out.push_back(*one);
    return out.size() == count && node.size() == count ? std::optional(std::move(out)) : std::nullopt;
}

// Lowercase, of the Latin letters: what a title and what is looked for have in common.
std::string plain(std::string_view text) {
    std::string out(text);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}

// What a hand is to do (`does` of `desktop.input`), all of it read before any is done.
std::expected<std::vector<Act::Step>, std::string> steps_of(const mlibs::json::Node& does) {
    std::vector<Act::Step> steps;
    const auto button_of = [](std::string_view name) { return name == "left" ? opensal::button::left : name == "right" ? opensal::button::right : name == "middle" ? opensal::button::middle : 0; };
    for (std::size_t i = 0; i < does.size(); ++i) {
        const auto one = does[i];
        const auto two = [&](std::string_view name) { return one[name] ? numbers(one[name], 2) : std::nullopt; };
        if (one["point"] || one["drag"]) {
            const auto to = two(one["drag"] ? "drag" : "point");
            if (!to) return std::unexpected(std::format("step {}: a place is [x, y]", i));
            const auto button = button_of(one["button"].text().value_or("left"));
            if (!button) return std::unexpected(std::format("step {}: a button is `left`, `right` or `middle`", i));
            if (one["drag"]) steps.push_back(Act::Drag{(*to)[0], (*to)[1], button});
            else steps.push_back(Act::Point{(*to)[0], (*to)[1]});
        } else if (const auto name = one["press"].text()) {
            const auto button = button_of(*name);
            if (!button) return std::unexpected(std::format("step {}: a press is of `left`, `right` or `middle`", i));
            steps.push_back(Act::Press{button, static_cast<int>(std::clamp<std::int64_t>(one["times"].integer().value_or(1), 1, 3))});
        } else if (one["scroll"]) {
            const auto by = two("scroll");
            if (!by) return std::unexpected(std::format("step {}: a scroll is [right, down], in steps of a wheel", i));
            steps.push_back(Act::Scroll{std::clamp((*by)[0], -100.0, 100.0), std::clamp((*by)[1], -100.0, 100.0)});
        } else if (const auto key = one["key"].text()) {
            const auto chord = opensal::keys::chord_of(*key);
            if (!chord) return std::unexpected(std::format("step {}: `{}` is no key: `Ctrl+S`, `F5`, `Left`, `a`", i, *key));
            steps.push_back(Act::Key{chord->symbol, chord->modifiers});
        } else if (const auto text = one["text"].text()) steps.push_back(Act::Text{std::string(*text)});
        else return std::unexpected(std::format("step {} is none of `point`, `press`, `drag`, `scroll`, `key`, `text`", i));
    }
    if (steps.empty()) return std::unexpected("`does` is a list of steps");
    return steps;
}
// The places it is at, as one area of what they are of; none: it says no place.
std::optional<std::array<double, 4>> area_of(std::span<const Act::Step> steps) {
    std::optional<std::array<double, 4>> area;    // left, top, right, bottom
    const auto at = [&](double x, double y) { area = area ? std::array{std::min((*area)[0], x), std::min((*area)[1], y), std::max((*area)[2], x), std::max((*area)[3], y)} : std::array{x, y, x, y}; };
    for (const auto& step : steps) {
        if (const auto* const to = std::get_if<Act::Point>(&step)) at(to->x, to->y);
        if (const auto* const to = std::get_if<Act::Drag>(&step)) at(to->x, to->y);
    }
    if (area) (*area)[2] -= (*area)[0], (*area)[3] -= (*area)[1];
    return area;
}

// Done, and of no window: what it left, and the way back.
void settles(Answer& answer, const Desktop& desktop, std::string_view address, std::string_view property, std::string_view value, const std::string& undo) {
    answer.changed(address, property, "set", value);
    if (!undo.empty()) answer.undo(undo);
    answer.data(std::format(R"({{"version":{},"undo":{}}})", desktop.version(), undo.empty() ? "null" : undo));
    answer.result();
}

// How the plane was looked at, as the request that looks at it so again.
std::string looks_again(const Facts& facts) {
    if (facts.view == openwx::name(layout::View::wuxian))
        return std::format(R"({{"op":"desktop.overview","camera":[{},{},{}]}})", facts.camera.at.x, facts.camera.at.y, facts.camera.zoom);
    const auto current = std::ranges::find(facts.workspaces, true, &Facts::Workspace::current);
    return std::format(R"({{"op":"desktop.show","workspace":{}}})", current == facts.workspaces.end() ? 1 : current->id);
}

bool stand(Desktop& desktop, WindowId window, std::string_view as) {
    if (as == "put_away") return desktop.put_away(window, true);
    if (as != "maximized" && as != "fullscreen" && as != "placed") return false;
    desktop.put_away(window, false);
    desktop.fullscreen(window, as == "fullscreen");
    return desktop.maximize(window, as == "maximized");
}

kernel::Card card() {
    return {.name = "desktop", .interface_name = "opendesk.desktop@0.2", .capabilities = {.observation = true, .control = true},
            .operations = desktop_catalog::catalog, .listing = desktop_catalog::listing, .guide = desktop_catalog::guide};
}

}  // namespace

DesktopSubject::DesktopSubject(Desktop& desktop, Oversight* oversight) : Carded{card()}, desktop_{desktop}, oversight_{oversight} {}

std::uint64_t DesktopSubject::state_hash() const { return desktop_.version(); }

std::vector<kernel::Term> DesktopSubject::terms() const {
    std::vector<kernel::Term> all;
    const auto                facts = desktop_.facts();
    for (const auto& w : facts.windows) {
        const auto* const program = program_of(facts, w.run);
        all.push_back({"window", w.title, std::format("a window of {}, in {}", program && !program->name.empty() ? program->name : "a program", w.workspace ? std::format("workspace {}", w.workspace) : "no workspace"),
                       std::format(R"({{"op":"desktop.focus","window":{}}})", w.id)});
    }
    for (const auto& w : facts.workspaces)
        if (!w.name.empty()) all.push_back({"workspace", w.name, std::format("workspace {}, {} windows", w.id, w.windows), std::format(R"({{"op":"desktop.show","workspace":{}}})", w.id)});
    return all;
}

// ── the desktop as a tree of what is on it ──

namespace {

// `window/3`: the number after this kind's name.
std::optional<std::uint64_t> numbered(std::string_view address, std::string_view kind) {
    if (!address.starts_with(kind) || address.size() <= kind.size() || address[kind.size()] != '/') return std::nullopt;
    std::uint64_t number = 0;
    const auto    digits = address.substr(kind.size() + 1);
    const auto [end, bad] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
    return bad == std::errc{} && end == digits.data() + digits.size() ? std::optional(number) : std::nullopt;
}

}  // namespace

std::optional<DesktopSubject::Place> DesktopSubject::place_of(const Request& request) const {
    constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kWrites{{{"desktop.focus", "focused"}, {"desktop.move", "workspace"}, {"desktop.place", "at"}, {"desktop.stand", "as"}, {"desktop.show", "current"}, {"desktop.workspace", ""}}};
    const auto        write = std::ranges::find(kWrites, std::string_view(request.op), &std::pair<std::string_view, std::string_view>::first);
    const std::string property(write == kWrites.end() ? std::string_view{} : write->second);
    if (request.op == "desktop.input") {
        // What it reaches of the window: who holds another part of it is not in the way.
        const auto steps = steps_of(request["does"]);
        auto       area = steps ? area_of(*steps) : std::nullopt;
        auto       window = static_cast<WindowId>(request["window"].integer().value_or(0));
        if (window == 0 && area) window = desktop_.window_at((*area)[0], (*area)[1]), area.reset();
        return Place{.address = window ? std::format("window/{}", window) : std::string("interface"), .property = {}, .reach = {.span = {}, .region = area}};
    }
    if (const auto window = request["window"].integer()) return Place{.address = std::format("window/{}", *window), .property = property, .reach = {}};
    if (const auto workspace = request["workspace"].integer()) return Place{.address = std::format("workspace/{}", *workspace), .property = property, .reach = {}};
    if (const auto program = request["program"].integer()) return Place{.address = std::format("program/{}", *program), .property = {}, .reach = {}};
    if (const auto agent = request["agent"].text()) return Place{.address = std::format("agent/{}", *agent), .property = {}, .reach = {}};
    if (request.op == "desktop.request") return Place{.address = "interface", .property = {}, .reach = {}};
    return Place{};
}

std::expected<std::vector<kernel::DesignNode>, std::string> DesktopSubject::children(std::string_view address) {
    const auto facts = desktop_.facts();
    std::vector<kernel::DesignNode> all;
    const auto windows = [&](const auto& of) {
        for (const auto& w : facts.windows)
            if (of(w)) all.push_back({.address = std::format("window/{}", w.id), .kind = "window", .label = w.title, .children = 0});
    };
    if (address.empty()) {
        for (const auto& w : facts.workspaces) all.push_back({.address = std::format("workspace/{}", w.id), .kind = "workspace", .label = w.name, .children = w.windows});
        windows([](const Window& w) { return w.workspace == 0; });
        for (const auto& p : facts.programs) all.push_back({.address = std::format("program/{}", p.run), .kind = "program", .label = p.name, .children = 0});
        return all;
    }
    if (const auto workspace = numbered(address, "workspace"); workspace && std::ranges::contains(facts.workspaces, static_cast<int>(*workspace), &Facts::Workspace::id))
        return windows([&](const Window& w) { return w.workspace == static_cast<int>(*workspace); }), all;
    if (properties(address)) return all;
    return std::unexpected(std::format("nothing on the desktop is at `{}`", address));
}
std::vector<kernel::NodeKind> DesktopSubject::kinds() const {
    return {{.kind = "workspace", .summary = "where windows are arranged by a rule", .insert = {}, .remove = {}, .move = {}, .duplicate = {}},
            {.kind = "window", .summary = "a window of a program's", .insert = {}, .remove = {}, .move = {}, .duplicate = {}},
            {.kind = "program", .summary = "who has windows here", .insert = {}, .remove = {}, .move = {}, .duplicate = {}}};
}
std::expected<std::vector<kernel::DesignProperty>, std::string> DesktopSubject::properties(std::string_view address) {
    using kernel::ValueType;
    const auto facts = desktop_.facts();
    std::vector<kernel::DesignProperty> all;
    // `write`: the request but its last value, which is the new one.
    const auto has = [&](std::string_view name, ValueType type, std::string value, std::string write = {}, std::string_view values = {}) {
        all.push_back({.name = std::string(name), .type = type, .value = std::move(value), .values = std::string(values), .unit = {}, .minimum = {}, .maximum = {}, .write = write.empty() ? std::string{} : write + R"({"$value":{}}})", .computed = {}});
    };
    if (address.empty()) {
        has("view", ValueType::text, json_text(facts.view)), has("current", ValueType::integer, std::format("{}", std::ranges::fold_left(facts.workspaces, 0, [](int current, const auto& w) { return w.current ? w.id : current; })), R"({"op":"desktop.show","workspace":)");
        has("dark", ValueType::boolean, std::format("{}", facts.dark), R"({"op":"desktop.appearance","dark":)"), has("stopped", ValueType::boolean, std::format("{}", facts.stopped));
        return all;
    }
    if (const auto number = numbered(address, "workspace")) {
        const auto w = std::ranges::find(facts.workspaces, static_cast<int>(*number), &Facts::Workspace::id);
        if (w != facts.workspaces.end()) {
            has("name", ValueType::text, json_text(w->name), std::format(R"({{"op":"desktop.workspace","workspace":{},"name":)", w->id));
            has("rule", ValueType::choice, json_text(w->rule), std::format(R"({{"op":"desktop.workspace","workspace":{},"rule":)", w->id), "tile stack");
            return all;
        }
    }
    if (const auto number = numbered(address, "window")) {
        const auto w = std::ranges::find(facts.windows, *number, &Window::id);
        if (w != facts.windows.end()) {
            const auto* const program = program_of(facts, w->run);
            has("title", ValueType::text, json_text(w->title)), has("program", ValueType::text, json_text(program ? program->name : "")), has("focused", ValueType::boolean, std::format("{}", w->focused));
            has("workspace", ValueType::integer, std::format("{}", w->workspace), std::format(R"({{"op":"desktop.move","window":{},"workspace":)", w->id));
            has("as", ValueType::choice, json_text(stands(*w)), std::format(R"({{"op":"desktop.stand","window":{},"as":)", w->id), "placed maximized fullscreen put_away");
            has("at", ValueType::vector, rect(w->at), std::format(R"({{"op":"desktop.place","window":{},"at":)", w->id));
            return all;
        }
    }
    if (const auto number = numbered(address, "program")) {
        const auto p = std::ranges::find(facts.programs, *number, &Facts::Program::run);
        if (p != facts.programs.end()) return has("name", ValueType::text, json_text(p->name)), has("actor", ValueType::text, json_text(p->actor)), has("speaks", ValueType::text, json_text(p->speaks)), all;
    }
    return std::unexpected(std::format("nothing on the desktop is at `{}`", address));
}

// In a window, by a pointer and a keyboard of who asks: the person's are not touched (`Desktop::act`).
void DesktopSubject::inputs(const Window* window, const Request& request, Answer& answer) {
    auto steps = steps_of(request["does"]);
    if (!steps) return answer.fail(openas::error_code::invalid_argument, steps.error());
    const auto count = steps->size();
    const auto act = desktop_.act({.who = openas::short_form(request.actor), .window = window ? window->id : 0, .steps = *std::move(steps)});
    works_.push_back({.act = act, .version = 0, .steps = count, .answer = answer.later()});
    worked();
}
// Those that are over are answered.
void DesktopSubject::worked() {
    std::erase_if(works_, [&](Works& one) {
        const auto came = desktop_.acted(one.act);
        if (!came) return false;
        auto&      answer = one.answer;
        const auto address = came->window ? std::format("window/{}", came->window) : std::string("interface");
        if (came->steps) answer.changed(address, "input", "set", std::format("{}", came->steps));
        const auto facts = desktop_.facts();
        const auto now = std::ranges::find(facts.windows, came->window, &Window::id);
        if (came->why.empty()) {
            answer.data(std::format(R"({{"version":{},"steps":{},"window":{},"undo":null}})", facts.version, came->steps, now == facts.windows.end() ? "null" : json(facts, *now)));
            answer.result();
            return true;
        }
        const auto how_far = came->steps ? std::format(" ({} of {} steps were done)", came->steps, one.steps) : std::string{};
        if (came->person) {
            answer.data(std::format(R"({{"held_by":"person","steps":{},"retry_after":{:.3f}}})", came->steps, came->again.count()));
            answer.fail(openas::error_code::refused, std::format("{}: try again after {:.2f} s{}", came->why, came->again.count(), how_far), openas::exit_code::failed,
                        R"([{"why":"what the program can do by its own operations needs no hand","request":{"op":"desktop.request","says":{"op":"describe"}}}])");
        } else {
            answer.data(std::format(R"({{"steps":{}}})", came->steps));
            answer.fail(openas::error_code::failed, std::format("{}{}", came->why, how_far), openas::exit_code::failed,
                        came->window ? std::format(R"([{{"why":"how that window is now","request":{{"op":"desktop.picture","window":{}}}}},{{"why":"to have it shown","request":{{"op":"desktop.focus","window":{}}}}}])", came->window, came->window)
                                     : std::string(R"([{"why":"the windows there are","request":{"op":"desktop.state"}}])"));
        }
        return true;
    });
}

void DesktopSubject::operate(std::string_view operation, const Request& request, Answer& answer) {
    const Facts facts = desktop_.facts();
    const auto  wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };

    // The window it is about, where it names one.
    const auto        id = request["window"].integer();
    const auto        found = std::ranges::find(facts.windows, static_cast<WindowId>(id.value_or(0)), &Window::id);
    const Window* const window = id && *id > 0 && found != facts.windows.end() ? &*found : nullptr;
    if (request["window"] && !window)
        return answer.fail(openas::error_code::not_found, std::format("there is no window {}", request["window"].dump()), openas::exit_code::failed,
                           R"([{"why":"the windows there are","request":{"op":"desktop.state"}}])");

    // Done, and what it left: the window as it is, or the desktop's version; and the way back.
    const auto done = [&](std::string address, std::string_view property, std::string value, std::string undo) {
        answer.changed(address, property, "set", value);
        if (!undo.empty()) answer.undo(undo);
        const Facts now = desktop_.facts();
        const auto  same = window ? std::ranges::find(now.windows, window->id, &Window::id) : now.windows.end();
        answer.data(same != now.windows.end() ? std::format(R"({{"version":{},"window":{},"undo":{}}})", now.version, json(now, *same), undo.empty() ? "null" : undo)
                                              : std::format(R"({{"version":{},"undo":{}}})", now.version, undo.empty() ? "null" : undo));
        answer.result();
    };
    const auto place_of = [](const Window& w) { return std::format("window/{}", w.id); };

    if (operation == "desktop.state") {
        const auto since = request["since"].integer();
        answer.data(since && static_cast<std::uint64_t>(*since) == facts.version ? std::format(R"({{"version":{},"same":true}})", facts.version) : json(facts));
        return answer.result();
    }
    if (operation == "desktop.wait") {
        const auto since = request["since"].integer();
        if (!since || *since < 0) return wrong("`since` is a `version` an answer gave");
        if (static_cast<std::uint64_t>(*since) != facts.version) {
            answer.data(json(facts));
            return answer.result();
        }
        const auto most = std::clamp(request["most"].number().value_or(30), 0.0, 60.0);
        waits_.push_back({facts.version, std::chrono::steady_clock::now() + std::chrono::microseconds{std::llround(most * 1e6)}, answer.later()});
        return;
    }
    if (operation == "desktop.log" || operation == "desktop.past") {
        if (!oversight_) return answer.fail(openas::error_code::not_found, "nothing is kept here of what was");
        if (operation == "desktop.log") answer.data(oversight_->log(static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0))), static_cast<std::size_t>(std::clamp<std::int64_t>(request["most"].integer().value_or(50), 1, 200))));
        else if (const auto version = request["version"].integer()) {
            const auto then = oversight_->past(static_cast<std::uint64_t>(std::max<std::int64_t>(0, *version)));
            if (!then) return answer.fail(openas::error_code::not_found, std::format("no moment of version {} is kept", *version), openas::exit_code::failed, R"([{"why":"those that are","request":{"op":"desktop.past"}}])");
            answer.data(*then);
        } else answer.data(oversight_->past());
        return answer.result();
    }
    if (operation == "desktop.find") {
        const auto wanted = plain(request["words"].text().value_or(""));
        std::vector<std::pair<int, const Window*>> all;
        for (const auto& w : facts.windows) {
            const auto* const program = program_of(facts, w.run);
            const auto        title = plain(w.title), name = plain(program ? program->name : "");
            int               score = 0;
            for (const auto word : wanted | std::views::split(' ')) {
                const std::string_view one{word};
                if (!one.empty()) score += title.contains(one) ? 2 : name.contains(one) ? 1 : 0;
            }
            if (score) all.emplace_back(score, &w);
        }
        std::ranges::stable_sort(all, std::ranges::greater{}, &std::pair<int, const Window*>::first);
        answer.data(std::format(R"({{"version":{},"windows":{}}})", facts.version, listed(all, [&](const auto& one) { return json(facts, *one.second); })));
        return answer.result();
    }
    if (operation == "desktop.picture") {
        // Of a window: what it draws, and what hangs out of it, a menu; with where that begins, for who points there next.
        std::optional<layout::Rect> region;
        layout::Rect                drawn;
        if (window && !window->surfaces.empty()) {
            drawn = window->surfaces.front().at;
            const auto left = std::ranges::min(window->surfaces, {}, [](const auto& s) { return s.at.x; }).at.x, top = std::ranges::min(window->surfaces, {}, [](const auto& s) { return s.at.y; }).at.y;
            double     right = 0, bottom = 0;
            for (const auto& s : window->surfaces) right = std::max(right, s.at.x + s.at.width), bottom = std::max(bottom, s.at.y + s.at.height);
            region = layout::Rect{left, top, right - left, bottom - top};
        }
        if (const auto one = request["screen"]) {
            const auto of = std::ranges::find(facts.screens, static_cast<std::uint32_t>(one.integer().value_or(0)), &Facts::Screen::number);
            if (of == facts.screens.end()) return wrong("`screen` is the number of one in `screens` of desktop.state");
            region = of->at;
        }
        if (const auto given = request["region"]) {
            const auto four = numbers(given, 4);
            if (!four || (*four)[2] <= 0 || (*four)[3] <= 0) return wrong("a region is [x, y, width, height], logical pixels");
            region = layout::Rect{(*four)[0], (*four)[1], (*four)[2], (*four)[3]};
        }
        auto       picture = desktop_.picture(region, window ? window->id : 0);
        const auto png = osal::png({.width = static_cast<std::uint32_t>(picture.width), .height = static_cast<std::uint32_t>(picture.height), .pixels = std::move(picture.pixels)});
        if (picture.width <= 0 || picture.height <= 0) return wrong("nothing of the screen is there");
        answer.data(std::format(R"({{"version":{},"width":{},"height":{},"from":[{},{}],"scale":{},"mime":"image/png","base64":"{}"}})", facts.version, picture.width, picture.height, number(region ? region->x - drawn.x : 0), number(region ? region->y - drawn.y : 0), number(region ? picture.width / region->width : picture.width / facts.screen.width), mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(png.data()), png.size()))));
        return answer.result();
    }
    if (operation == "desktop.request") {
        // Of a window's program; of none, the one that draws the desktop's interface.
        const auto run = window ? std::optional{window->run} : desktop_.interface();
        if (!run) return answer.fail(openas::error_code::not_found, "nothing draws this desktop's interface now: a window's program is asked with `window`");
        const auto* const program = window ? program_of(facts, window->run) : nullptr;
        return requests(*run, window ? program && !program->name.empty() ? program->name : window->title : "interface", request, answer);
    }
    if (operation == "desktop.focus") {
        const auto before = std::ranges::find(facts.windows, true, &Window::focused);
        desktop_.focus(window->id);
        return done(place_of(*window), "focused", "true", before == facts.windows.end() || before->id == window->id ? "" : std::format(R"({{"op":"desktop.focus","window":{}}})", before->id));
    }
    if (operation == "desktop.close") {
        desktop_.close(window->id);
        return done(place_of(*window), "asked_to_close", "true", "");
    }
    if (operation == "desktop.move") {
        const auto to = request["workspace"].integer();
        if (!to || *to < 0 || *to > 9) return wrong("a workspace is 1 to 9; 0 is the plane itself");
        desktop_.move_to(window->id, static_cast<int>(*to));
        return done(place_of(*window), "workspace", std::format("{}", *to), std::format(R"({{"op":"desktop.move","window":{},"workspace":{}}})", window->id, window->workspace));
    }
    if (operation == "desktop.place") {
        const auto at = numbers(request["at"], 4);
        if (!at || (*at)[2] < 1 || (*at)[3] < 1) return wrong("a place is [x, y, width, height], logical pixels");
        if (!desktop_.place(window->id, {(*at)[0], (*at)[1], (*at)[2], (*at)[3]}))
            return answer.fail(openas::error_code::refused, std::format("window {} cannot be put anywhere now: it takes the whole screen, or its workspace is not shown", window->id), openas::exit_code::failed,
                               std::format(R"([{{"why":"let it stand as it was placed","request":{{"op":"desktop.stand","window":{0},"as":"placed"}}}},{{"why":"see it","request":{{"op":"desktop.focus","window":{0}}}}}])", window->id));
        const auto put = desktop_.facts();  // where the workspace arranges its windows, the size is its rule's
        return done(place_of(*window), "at", rect(std::ranges::find(put.windows, window->id, &Window::id)->at), std::format(R"({{"op":"desktop.place","window":{},"at":{}}})", window->id, rect(window->at)));
    }
    if (operation == "desktop.stand") {
        const auto as = request["as"].text().value_or("");
        if (!stand(desktop_, window->id, as)) return wrong("a window is maximized, fullscreen, put_away or placed");
        return done(place_of(*window), "as", json_text(as), std::format(R"({{"op":"desktop.stand","window":{},"as":"{}"}})", window->id, stands(*window)));
    }
    if (operation == "desktop.show") {
        const auto to = request["workspace"].integer();
        const auto on = request["screen"].integer().value_or(0);
        const auto screen = std::ranges::find(facts.screens, static_cast<std::uint32_t>(on), &Facts::Screen::number);
        if (on != 0 && screen == facts.screens.end()) return wrong("`screen` is the number of one in `screens` of desktop.state");
        desktop_.step_back(false);
        if (!to || !desktop_.show(static_cast<int>(std::clamp<std::int64_t>(*to, 0, 1000)), static_cast<std::uint32_t>(on))) return wrong("a workspace is 1 to 9");
        return done("", "shows", std::format("{}", *to), on == 0 || screen == facts.screens.begin() ? looks_again(facts) : std::format(R"({{"op":"desktop.show","workspace":{},"screen":{}}})", screen->workspace, on));
    }
    if (operation == "desktop.screen") {
        const auto screen = std::ranges::find(facts.screens, static_cast<std::uint32_t>(request["screen"].integer().value_or(0)), &Facts::Screen::number);
        const auto at = numbers(request["at"], 2);
        const bool first = request["first"].boolean().value_or(false);
        if (screen == facts.screens.end()) return wrong("`screen` is the number of one in `screens` of desktop.state");
        if ((request["at"] && !at) || (!at && !first)) return wrong("`at` is [x, y], where its top left lies beside the first; or `first` is true");
        const auto& was = facts.screens.front();
        const auto  back = first && screen != facts.screens.begin() ? std::format(R"({{"op":"desktop.screen","screen":{},"first":true}})", was.number)
                                                                    : std::format(R"({{"op":"desktop.screen","screen":{},"at":[{},{}]}})", screen->number, number(screen->at.x), number(screen->at.y));
        desktop_.put_screen(screen->number, at ? std::optional(layout::Point{(*at)[0], (*at)[1]}) : std::nullopt, first);
        return done(std::format("screen/{}", screen->number), first ? "first" : "at", first ? "true" : std::format("[{},{}]", (*at)[0], (*at)[1]), back);
    }
    if (operation == "desktop.overview") {
        if (const auto camera = request["camera"]) {
            const auto three = numbers(camera, 3);
            if (!three || (*three)[2] <= 0) return wrong("a camera is [x, y, zoom]");
            desktop_.step_back(true);
            desktop_.look({.at = {(*three)[0], (*three)[1]}, .zoom = (*three)[2]});
        } else desktop_.show_all();
        return done("", "shows", "\"plane\"", looks_again(facts));
    }
    if (operation == "desktop.workspace") {
        const auto number = request["workspace"].integer().value_or(0);
        const auto was = std::ranges::find(facts.workspaces, static_cast<int>(number), &Facts::Workspace::id);
        if (was == facts.workspaces.end()) return answer.fail(openas::error_code::not_found, std::format("there is no workspace {}", number));
        const auto name = request["name"].text();
        const auto rule = request["rule"].text();
        const auto known = rule ? openwx::rule_named(*rule) : std::nullopt;
        if (rule && !known) return wrong("a rule is `tile` or `stack`");
        if (name && name->size() > 100) return wrong("a name is at most 100 bytes");
        if (name) desktop_.rename(was->id, std::string(*name));
        if (known) desktop_.rule(was->id, *known);
        return done(std::format("workspace/{}", was->id), "", "", std::format(R"({{"op":"desktop.workspace","workspace":{},"name":{},"rule":"{}"}})", was->id, json_text(was->name), was->rule));
    }
    if (operation == "desktop.appearance") {
        const auto dark = request["dark"].boolean();
        if (!dark) return wrong("`dark` is true or false");
        desktop_.dark(*dark);
        return done("", "dark", *dark ? "true" : "false", std::format(R"({{"op":"desktop.appearance","dark":{}}})", facts.dark));
    }
    if (operation == "desktop.dismiss") {
        const auto run = request["program"].integer().value_or(0);
        if (run <= 0 || !desktop_.dismiss(static_cast<std::uint64_t>(run))) return answer.fail(openas::error_code::not_found, std::format("there is no program {}", run));
        std::erase_if(runs_, [&](const Runs& one) { return one.run == static_cast<std::uint64_t>(run); });
        return done(std::format("program/{}", run), "", "", "");
    }
    if (operation == "desktop.pointed") {
        if (!oversight_ || !oversight_->may_see(request.actor))
            return answer.fail(openas::error_code::refused, "what the person points at is for an agent that administers the desktop or owns it: ask the person which one they mean", openas::exit_code::failed,
                               R"([{"why":"let them choose","request":{"op":"desktop.ask","text":"Which one do you mean?","choices":["…","…"]}}])");
        const auto why = request["why"].text().value_or("");
        if (why.empty()) return wrong("`why` says what it is needed for: the person reads it");
        oversight_->saw(request.actor, why);
        const auto        at = desktop_.pointed();
        const auto        titled = [&](WindowId of) {
            const auto it = std::ranges::find(facts.windows, of, &Window::id);
            return it == facts.windows.end() ? std::string("null") : json(facts, *it);
        };
        answer.data(std::format(R"({{"window":{},"surface":{},"at":[{},{}],"typed_to":{}}})", titled(at.window), at.surface, number(at.x), number(at.y), at.typed_to));
        return answer.result();
    }
    if (operation == "desktop.look_at") {
        const auto why = request["why"].text().value_or("");
        if (why.empty() || why.size() > 500) return wrong("`why` is what the person is to look at it for, in at most 500 bytes");
        Facts::LookAt what{.number = 0, .who = openas::short_form(request.actor), .why = why, .window = window ? window->id : 0, .at = {}, .stays = request["stays"].boolean().value_or(false)};
        if (const auto given = request["at"]) {
            const auto four = numbers(given, 4);
            if (!four || (*four)[2] <= 0 || (*four)[3] <= 0) return wrong("a place is [x, y, width, height], logical pixels of the window, or of the screen where there is none");
            what.at = layout::Rect{(*four)[0], (*four)[1], (*four)[2], (*four)[3]};
        }
        if (!oversight_) return answer.fail(openas::error_code::not_found, "nobody is there to look");
        const auto shown = oversight_->look_at(std::move(what));
        answer.undo(std::format(R"({{"op":"desktop.looked","number":{}}})", shown));
        answer.data(std::format(R"({{"version":{},"number":{},"undo":{{"op":"desktop.looked","number":{}}}}})", desktop_.version(), shown, shown));
        return answer.result();
    }
    if (operation == "desktop.looked") {
        const auto which = request["number"].integer().value_or(0);
        if (!oversight_ || which <= 0 || !oversight_->looked(static_cast<std::uint64_t>(which))) return answer.fail(openas::error_code::not_found, std::format("nothing of number {} is shown", which));
        answer.data(std::format(R"({{"version":{}}})", desktop_.version()));
        return answer.result();
    }
    if (operation == "desktop.ask") {
        const auto text = request["text"].text().value_or("");
        std::vector<std::string> choices;
        for (const auto& each : request["choices"].items())
            if (const auto said = each.text(); said && !said->empty()) choices.push_back(*said);
        const std::string why(request["why"].text().value_or(""));
        if (text.empty() || text.size() > 1000 || std::ranges::count(text, '\n') > 12) return wrong("`text` is the question, at most 1000 bytes in twelve lines");
        if (why.size() > 500 || std::ranges::count(why, '\n') > 6) return wrong("`why` is at most 500 bytes in six lines");
        if (choices.size() < 2 || choices.size() > 5 || choices.size() != request["choices"].size()) return wrong("`choices` are two to five answers");
        if (std::ranges::any_of(choices, [](const std::string& each) { return each.size() > 100 || each.contains('\n'); })) return wrong("an answer is one line of at most 100 bytes");
        if (!oversight_) return answer.fail(openas::error_code::not_found, "nobody is there to be asked");
        const auto most = std::clamp(request["most"].number().value_or(600), 1.0, 3600.0);
        return oversight_->ask({.actor = request.actor, .text = std::string(text), .why = why, .choices = choices, .until = std::chrono::steady_clock::now() + std::chrono::milliseconds{std::llround(most * 1e3)},
                                .then = [choices, one = std::make_shared<Answer>(answer.later())](Oversight::Chosen chosen) {
                                    if (!chosen && chosen.error() == Oversight::None::stopped) return one->fail(openas::error_code::refused, "the person stopped the agents");
                                    one->data(chosen ? std::format(R"({{"choice":{},"text":{}}})", *chosen, json_text(choices[*chosen])) : std::string(R"({"unanswered":true})"));
                                    one->result();
                                }});
    }
    if (operation == "desktop.level") {
        if (!oversight_) return answer.fail(openas::error_code::not_found, "no agent works here");
        const auto name = request["agent"].text().value_or("");
        const auto given = request["level"].text();
        const auto level = given ? control::parse_level(*given) : std::nullopt;
        if (given && !level) return wrong("a level is `observe`, `propose`, `edit` or `open`");
        const auto says = [name = std::string(name)](std::optional<control::Level> one) { return std::format(R"({{"op":"desktop.level","agent":{}{}}})", json_text(name), one ? std::format(R"(,"level":"{}")", control::level_name(*one)) : std::string{}); };
        return oversight_->level(request.actor, name, level, [this, level, says, address = std::format("agent/{}", name), one = std::make_shared<Answer>(answer.later())](const std::expected<std::optional<control::Level>, std::string>& was) {
            if (!was) return one->fail(openas::error_code::refused, was.error());
            settles(*one, desktop_, address, "level", level ? json_text(control::level_name(*level)) : std::string("null"), says(*was));
        });
    }
    if (operation == "desktop.grants" || operation == "desktop.grant" || operation == "desktop.take_back") {
        if (!oversight_) return answer.fail(openas::error_code::not_found, "no agent works here");
        const auto written = [](const Oversight::Given& each) {
            return std::format(R"({{"number":{},"grant":{},"by":{},"used":{}}})", each.number, json_text(openas::format(each.grant)), json_text(each.by), std::chrono::duration_cast<std::chrono::seconds>(each.used.time_since_epoch()).count());
        };
        const auto later = [&] { return std::make_shared<Answer>(answer.later()); };
        const auto refused = [](Answer& one, std::string_view why) { one.fail(openas::error_code::refused, why, openas::exit_code::failed, R"([{"why":"who may what here","request":{"op":"desktop.grants"}}])"); };
        if (operation == "desktop.grants") {
            answer.data(std::format(R"({{"you":{},"position":{},"grants":{},"left_to_admin":{},"ends_unused":{}}})", json_text(openas::short_form(request.actor)), json_text(name_of(oversight_->position_of(request.actor))), listed(oversight_->granted(), written),
                                    listed(oversight_->terms().gives, [](const Oversight::Kind& each) { return json_text(openas::format({.actor = {openas::Kind::agent, "any", {}}, .effect = each.effect, .scope = each.scope, .places = {}, .until = {}, .runs = {}, .answers = {}}).substr(10)); }),
                                    oversight_->terms().unused.count()));
            return answer.result();
        }
        if (operation == "desktop.grant") {
            auto what = openas::parse_grant(request["grant"].text().value_or(""));
            if (!what) return wrong("`grant` is written as openas writes one: `agent:dev=external@desktop.close#desktop/window/3`");
            if (const auto seconds = request["for"].number()) {
                if (*seconds < 1 || *seconds > 86400.0 * 365) return wrong("`for` is in seconds, at most a year");
                what->until = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) + std::chrono::seconds{std::llround(*seconds)};
            }
            const auto why = std::string(request["intent"].text().value_or(request["why"].text().value_or("")));
            return oversight_->grant(request.actor, *std::move(what), why, [this, refused, one = later()](const std::expected<Oversight::Given, std::string>& given) {
                if (!given) return refused(*one, given.error());
                settles(*one, desktop_, std::format("grant/{}", given->number), "grant", json_text(openas::format(given->grant)), std::format(R"({{"op":"desktop.take_back","number":{}}})", given->number));
            });
        }
        return oversight_->take_back(request.actor, static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["number"].integer().value_or(0))), [this, refused, one = later()](const std::expected<Oversight::Given, std::string>& was) {
            if (!was) return refused(*one, was.error());
            settles(*one, desktop_, std::format("grant/{}", was->number), "grant", "null", std::format(R"({{"op":"desktop.grant","grant":{}}})", json_text(openas::format(was->grant))));
        });
    }
    if (operation == "desktop.stop" || operation == "desktop.go_on") {
        if (!oversight_) return answer.fail(openas::error_code::not_found, "no agent works here");
        const bool stops = operation == "desktop.stop";
        if (!stops && !request.persons_own()) return answer.fail(openas::error_code::refused, "the person who stopped the agents says when they go on");
        if (oversight_->stopped() != stops) oversight_->stop(stops, openas::short_form(request.actor));
        return done("", "stopped", stops ? "true" : "false", {});
    }
    if (operation == "desktop.programs") {
        const auto wanted = plain(request["words"].text().value_or(""));
        auto       all = oversight_ && oversight_->programs() ? oversight_->programs()->all() : std::vector<Startable>{};
        std::erase_if(all, [&](const Startable& one) {
            const auto of = plain(std::format("{} {} {}", one.name, one.title, one.summary));
            return std::ranges::any_of(wanted | std::views::split(' '), [&](const auto word) { return !of.contains(std::string_view{word}); });
        });
        answer.data(std::format(R"({{"programs":{}}})", listed(all, [](const Startable& one) { return json(one); })));
        return answer.result();
    }
    if (operation == "desktop.start") return starts(facts, request, answer);
    if (operation == "desktop.install" || operation == "desktop.previous" || operation == "desktop.uninstall") return installs(operation, request, answer);
    if (operation == "desktop.input") return inputs(window, request, answer);
    answer.fail(openas::error_code::not_found, std::format("the desktop has no operation `{}`", operation));
}

// ── a program asked in its own words ──

namespace {

constexpr auto kPatience = std::chrono::seconds{30};     // for a program to answer
constexpr auto kIdle = std::chrono::minutes{5};          // a conversation nobody uses is ended
constexpr auto kComesIn = std::chrono::seconds{30};      // a program that was started has shown itself by then

opensal::surface::May may_of(openas::Effect most) {
    using opensal::surface::May;
    switch (most) {
        case openas::Effect::read: return May::read;
        case openas::Effect::reversible: return May::reversible;
        case openas::Effect::irreversible: return May::irreversible;
        case openas::Effect::external: return May::external;
    }
    return May::read;
}

}  // namespace

void DesktopSubject::converses(std::uint64_t run, const std::string& who, openas::Effect most, std::string says, std::function<void(const Conversation::Asked&)> then) {
    const auto asked = std::make_shared<Conversation::Asked>();
    asked->then = std::move(then);
    const auto fails = [&](std::string why, std::string_view code = openas::error_code::failed) { asked->failed = std::move(why), asked->code = code, asked->over = true, asked->then(*asked); };
    auto found = std::ranges::find_if(conversations_, [&](const auto& one) { return one->run == run && one->who == who && one->most == most && !one->inbox->over(); });
    if (found == conversations_.end()) {
        auto end = desktop_.read(run, who, may_of(most));
        if (!end) return fails(end.error(), openas::error_code::not_found);
        auto made = std::make_unique<Conversation>();
        made->run = run, made->who = who, made->most = most, made->end = *std::move(end);
        made->inbox = std::make_unique<osal::link::Inbox>(made->end, [&desktop = desktop_] { desktop.wake(); });
        conversations_.push_back(std::move(made));
        found = std::prev(conversations_.end());
    }
    Conversation& conversation = **found;
    conversation.used = std::chrono::steady_clock::now();
    asked->until = conversation.used + kPatience;
    const auto line = conversation.exchange.ask(says, [asked](std::string_view record, bool last) {
        if (asked->over) return;
        asked->records.emplace_back(record);
        if (last) asked->over = true, asked->then(*asked);
    });
    if (!line) return fails(line.error());
    for (std::string_view left = *line; !left.empty(); left.remove_prefix(std::min(left.size(), osal::link::End::kMostBytes)))
        if (!conversation.end->send(std::as_bytes(std::span(left.substr(0, osal::link::End::kMostBytes))))) return fails("the program is gone");
    conversation.asked.push_back(asked);
}

namespace {

// What a program said last of a request that it did not do: openas's word for it (its `code`); "" where it did it.
std::string refused_as(const std::vector<std::string>& records) {
    for (const auto& line : records)
        if (const auto record = mlibs::json::Document::parse(line, "record"); record && record->root()["kind"].text() == "error") return std::string(record->root()["code"].text().value_or("failed"));
    return {};
}
// An operation as a program describes it: its effect, and what it says of it.
struct Described {
    openas::Effect effect { openas::Effect::external };
    std::string    summary;
};
std::optional<Described> described(const std::vector<std::string>& records, std::string_view operation) {
    std::optional<Described> out;
    const auto               looks = [&](this const auto& self, mlibs::json::Node node) -> void {
        if (out) return;
        if (node.is_object()) {
            if (node["name"].text() == operation && node["effect"].is_string()) {
                const auto effect = openas::parse_effect(*node["effect"].text());
                out = Described{effect.value_or(openas::Effect::external), std::string(node["description"].text().value_or(node["summary"].text().value_or("")))};
                return;
            }
            for (const auto& [key, value] : node.members()) self(value);
        } else if (node.is_array()) {
            for (const auto& value : node.items()) self(value);
        }
    };
    for (const auto& line : records)
        if (const auto record = mlibs::json::Document::parse(line, "record")) looks(record->root());
    return out;
}

}  // namespace

// A program is asked for whoever asks the desktop, up to the most they may do there. What is beyond that, or what the
// program would have its person asked about, the person is asked here, by the core's own words: a yes is for that one
// request, which then goes again as one that is allowed. A program is never told by an agent that its person agreed.
void DesktopSubject::requests(std::uint64_t run, std::string_view program, const Request& request, Answer& answer) {
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    const auto says = request["says"];
    if (!says.is_object() || !says["op"].is_string()) return wrong(R"(`says` is a request of the program's protocol: {"op":"describe"})");
    if (says["actor"] || says["re"]) return wrong("who asks, and the request's `re`, are said by the desktop");
    if (says["answer"]) return wrong("whether the person agreed is the desktop's to say: ask as if nobody had, and they are asked where that is needed");
    const auto who = openas::short_form(request.actor);
    const auto most = oversight_ ? oversight_->most(request.actor) : openas::Effect::external;
    const auto later = std::make_shared<Answer>(answer.later());
    const auto passes_on = [later, run](const Conversation::Asked& came) {
        if (!came.failed.empty()) return later->fail(came.code, came.failed);
        std::string records;
        for (const auto& one : came.records) records += (records.empty() ? "" : ",") + one;
        later->data(std::format(R"({{"run":{},"content":"program","answers":[{}]}})", run, records));
        later->result();
    };
    const std::string asks = says.dump();
    auto* const       approvals = oversight_ ? oversight_->books().approvals.get() : nullptr;
    if (const auto approval = request["approval"].integer(); approval && *approval > 0 && approvals) {
        if (!approvals->admits(static_cast<std::uint64_t>(*approval), openas::format(request.actor), request.op, {}, {}, request.document->root().dump()))
            return later->fail(openas::error_code::refused, std::format("approval {} does not let this run: it waits, was refused or used, or was given for another request", *approval), openas::exit_code::failed,
                               std::format(R"([{{"why":"how it stands","request":{{"op":"approvals","approval":{}}}}}])", *approval));
        // The yes is told to the program as its person's.
        return converses(run, who, openas::Effect::external, asks.substr(0, asks.size() - 1) + R"(,"answer":"yes"})", passes_on);
    }
    const bool may_ask = approvals && request.actor.kind != openas::Kind::person && !oversight_->stopped();
    converses(run, who, most, asks, [=, this, program = std::string(program), operation = std::string(*says["op"].text()), actor = request.actor, line = request.document->root().dump(), op = request.op](const Conversation::Asked& came) {
        const auto code = came.failed.empty() ? refused_as(came.records) : std::string{};
        if (!may_ask || (code != openas::error_code::needs_answer && code != openas::error_code::refused)) return passes_on(came);
        // What it would do, by the program's own catalog, says whether it was the effect that kept it.
        converses(run, who, most, std::format(R"({{"op":"describe","operation":{}}})", kernel::json_text(operation)), [=, this, records = came](const Conversation::Asked& answered) {
            const auto is = answered.failed.empty() ? described(answered.records, operation) : std::nullopt;
            if (!is || (code == openas::error_code::refused && is->effect <= most)) return passes_on(records);
            const auto id = oversight_->books().approvals->ask({.id = 0, .subject = "desktop", .operation = op, .request = line, .actor = actor, .effect = is->effect,
                                                                .basis = std::format("{}: {}", program, is->summary), .state = {}, .scope = {}, .by = {}, .through = {}, .via = {}, .about = {}});
            desktop_.wake();
            later->data(std::format(R"({{"pending":{}}})", id));
            later->fail(openas::error_code::needs_answer, std::format("`{}` waits for the person's answer: approval {}. Go on with other work; send this request again with \"approval\":{} once it is granted", operation, id, id),
                        openas::exit_code::needs_answer, std::format(R"([{{"why":"whether it is answered","request":{{"op":"approvals","approval":{}}}}}])", id));
        });
    });
}

// What a program answered goes to who asked; one that does not answer in time is answered for.
void DesktopSubject::hears(Conversation& conversation) {
    while (const auto received = conversation.inbox->next()) conversation.exchange.hear({reinterpret_cast<const char*>(received->bytes.data()), received->bytes.size()});
    const auto now = std::chrono::steady_clock::now();
    // (One that is over may ask again in another conversation.)
    for (const auto& one : std::vector(conversation.asked)) {
        if (one->over || (!conversation.inbox->over() && now < one->until)) continue;
        one->failed = conversation.inbox->over() ? "the program ended the conversation" : "the program does not answer", one->over = true;
        one->then(*one);
    }
    std::erase_if(conversation.asked, [](const auto& one) { return one->over; });
}

// ── programs, started and installed ──

void DesktopSubject::starts(const Facts& facts, const Request& request, Answer& answer) {
    static std::atomic<std::uint64_t> places{0};
    Programs* const programs = oversight_ ? oversight_->programs() : nullptr;
    if (!programs) return answer.fail(openas::error_code::not_found, "no program is started by this desktop");
    const std::string name(request["name"].text().value_or(""));
    // It comes in at a place of its own, which says who it is and on whose behalf it runs, and lets nobody else in.
    const bool person = request.actor.kind == openas::Kind::person;
    const auto all = programs->all();
    const auto known = std::ranges::find(all, name, &Startable::name);
    Begins     one{.place = oversight_->folder() / std::format("start-{}", ++places), .name = name, .title = known == all.end() ? name : known->title, .actor = person ? std::string{} : openas::short_form(request.actor), .were = {},
                   .until = std::chrono::steady_clock::now() + kComesIn, .ended = {}, .answer = answer.later()};
    std::ranges::transform(facts.programs, std::back_inserter(one.were), &Facts::Program::run);
    const std::string position(person ? std::string_view{} : name_of(oversight_->position_of(request.actor)));
    if (const auto listens = desktop_.listen(one.place, {.name = name, .actor = one.actor, .confined = {}, .position = position}); !listens) return one.answer.fail(openas::error_code::failed, listens.error());
    auto started = programs->start(name, one.place);
    if (!started) {
        (void)desktop_.listens_no_more(one.place);
        return one.answer.fail(openas::error_code::failed, started.error(), openas::exit_code::failed, R"([{"why":"what can be started","request":{"op":"desktop.programs"}}])");
    }
    one.ended = std::move(*started);
    begins_.push_back(std::move(one));
}
std::filesystem::path path_of(std::string_view utf8) { return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size())); }
void DesktopSubject::installs(std::string_view operation, const Request& request, Answer& answer) {
    Programs* const programs = oversight_ ? oversight_->programs() : nullptr;
    if (!programs) return answer.fail(openas::error_code::not_found, "no program is installed by this desktop");
    const std::string name(request["name"].text().value_or(""));
    if (operation == "desktop.uninstall") {
        if (const auto gone = programs->uninstall(name); !gone) return answer.fail(openas::error_code::not_found, gone.error());
        answer.changed("application/" + name, "version", "remove", "null");
        answer.data(std::format(R"({{"uninstalled":{}}})", json_text(name)));
        return answer.result();
    }
    const auto file = path_of(request["file"].text().value_or(""));
    std::string digest;
    if (const auto approval = request["approval"].integer(); operation == "desktop.install" && approval) {
        const auto asked = oversight_->as_asked(static_cast<std::uint64_t>(*approval), file);
        if (!asked) return answer.fail(openas::error_code::stale, "the file is another than the one the person was asked about: ask again");
        digest = *asked;
    }
    const auto were = programs->all();
    const auto placed = operation == "desktop.previous" ? programs->previous(name) : programs->install(file, request["publisher"].text().transform([](const auto& key) { return std::string(key); }), digest);
    if (!placed) return answer.fail(openas::error_code::failed, placed.error());
    // One put in the place of the same version is not kept beside it: there is no way back to that one.
    const bool same = operation == "desktop.install" && std::ranges::any_of(were, [&](const Startable& each) { return each.installed && each.name == placed->name && each.version == placed->version; });
    const auto undo = same ? std::string{} : placed->before.empty() ? std::format(R"({{"op":"desktop.uninstall","name":{}}})", json_text(placed->name)) : std::format(R"({{"op":"desktop.previous","name":{}}})", json_text(placed->name));
    answer.changed("application/" + placed->name, "version", "set", json_text(placed->version));
    if (!same) answer.undo(undo);
    answer.data(std::format(R"({{"installed":{},"undo":{}}})", json(*placed), same ? "null" : undo));
    answer.result();
}

void DesktopSubject::poll() {
    if (!begins_.empty()) {
        const auto facts = desktop_.facts();
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(begins_, [&](Begins& one) {
            const auto came = std::ranges::find_if(facts.programs, [&](const Facts::Program& program) { return program.name == one.name && program.actor == one.actor && !std::ranges::contains(one.were, program.run); });
            const auto ended = came == facts.programs.end() && one.ended ? one.ended() : std::nullopt;
            if (came == facts.programs.end() && !ended && now < one.until) return false;
            (void)desktop_.listens_no_more(one.place);
            if (came == facts.programs.end()) {
                one.answer.fail(openas::error_code::failed, ended ? std::format("`{}` ended with {} before it showed anything", one.name, *ended) : std::format("`{}` was started and did not come in within {} s", one.name, std::chrono::duration_cast<std::chrono::seconds>(kComesIn).count()));
                return true;
            }
            const auto undo = std::format(R"({{"op":"desktop.dismiss","program":{}}})", came->run);
            one.answer.changed(std::format("program/{}", came->run), "", "insert", json_text(one.name));
            one.answer.undo(undo);
            one.answer.data(std::format(R"({{"version":{},"program":{},"name":{},"undo":{}}})", facts.version, came->run, json_text(one.name), undo));
            one.answer.result();
            if (one.ended) runs_.push_back({.run = came->run, .title = one.title, .ended = std::move(one.ended)});
            return true;
        });
    }
    ends();
    worked();
    for (std::size_t index = 0; index < conversations_.size(); ++index) hears(*conversations_[index]);    // hearing one may begin another
    std::erase_if(conversations_, [now = std::chrono::steady_clock::now()](const auto& one) { return one->asked.empty() && (one->inbox->over() || now - one->used > kIdle); });
    if (waits_.empty()) return;
    const auto version = desktop_.version();
    const auto now = std::chrono::steady_clock::now();
    std::string all;
    std::erase_if(waits_, [&](Waits& one) {
        const bool other = one.since != version;
        if (!other && now < one.until) return false;
        if (other && all.empty()) all = json(desktop_.facts());
        one.answer.data(other ? all : std::format(R"({{"version":{},"same":true}})", version));
        one.answer.result();
        return true;
    });
}
void DesktopSubject::ends() {
    const auto goes = [](const Runs& one) { return one.until != std::chrono::steady_clock::time_point{}; };
    if (runs_.empty() || (std::exchange(seen_, desktop_.version()) == desktop_.version() && std::ranges::none_of(runs_, goes))) return;
    const auto facts = desktop_.facts();
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(runs_, [&](Runs& one) {
        if (std::ranges::contains(facts.programs, one.run, &Facts::Program::run)) return false;
        if (!goes(one)) one.until = now + kComesIn;
        const auto code = one.ended();
        if (code && *code != 0 && oversight_) oversight_->ended(one.title);
        return code || now >= one.until;
    });
}
std::optional<std::chrono::steady_clock::time_point> DesktopSubject::next() const {
    std::optional<std::chrono::steady_clock::time_point> first;
    const auto by = [&](std::chrono::steady_clock::time_point until) { first = first ? std::min(*first, until) : until; };
    for (const auto& one : waits_) by(one.until);
    if (!begins_.empty() || std::ranges::any_of(runs_, [](const Runs& one) { return one.until != std::chrono::steady_clock::time_point{}; }))
        by(std::chrono::steady_clock::now() + std::chrono::milliseconds{100});    // whether it ended is looked for
    for (const auto& one : conversations_)
        for (const auto& asked : one->asked) by(asked->until);
    return first;
}

// ── the interface ──

namespace {

std::uint64_t version_of(const Desktop::PointerNow& pointer, bool places) { return places ? pointer.moved : pointer.version; }
std::string told(const Desktop::PointerNow& pointer, bool places) {
    return std::format(R"({{"version":{},"name":{},"pressed":{},"sought":{},"screen":{},"scale":{},"at":[{},{}]}})", version_of(pointer, places), json_text(pointer.name), pointer.pressed, pointer.sought, pointer.screen, number(pointer.scale), number(pointer.at.x), number(pointer.at.y));
}

}  // namespace

InterfaceSubject::InterfaceSubject(Desktop& desktop)
    : Carded{{.name = "interface", .interface_name = "opendesk.interface@0.2", .capabilities = {.observation = false, .control = true}, .operations = interface_catalog::catalog,
              .listing = interface_catalog::listing, .guide = interface_catalog::guide}},
      desktop_{desktop} {}
std::uint64_t InterfaceSubject::state_hash() const { return 0; }

void InterfaceSubject::operate(std::string_view operation, const Request& request, Answer& answer) {
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    if (operation == "interface.present") {
        const auto             windows = request["windows"];
        std::vector<Presented> all;
        for (std::size_t i = 0; i < windows.size(); ++i) {
            const auto six = numbers(windows[i], 6);
            if (!six || (*six)[0] < 1 || (*six)[3] <= 0 || (*six)[4] <= 0) return wrong("a window is [window, x, y, width, height, opacity]");
            all.push_back({static_cast<WindowId>((*six)[0]), {(*six)[1], (*six)[2], (*six)[3], (*six)[4]}, std::clamp((*six)[5], 0.0, 1.0)});
        }
        desktop_.present(static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["version"].integer().value_or(0))), all);
        return answer.result();
    }
    if (operation == "interface.room") {
        const auto four = numbers(request["kept"], 4);
        if (!four || std::ranges::any_of(*four, [](double each) { return each < 0 || each > 1000; })) return wrong("what is kept is [top, right, bottom, left], logical pixels");
        desktop_.room({(*four)[0], (*four)[1], (*four)[2], (*four)[3]});
        return answer.result();
    }
    if (operation == "interface.type") {
        desktop_.type_to_interface(request["on"].boolean().value_or(true));
        return answer.result();
    }
    if (operation == "interface.style") {
        Style style = desktop_.style();
        const std::array<std::pair<std::string_view, std::uint32_t*>, 8> parts{{{"ground", &style.ground}, {"space", &style.space}, {"title", &style.title}, {"title_focused", &style.title_focused}, {"ink_focused", &style.ink_focused},
                                                                                {"ink", &style.ink}, {"edge", &style.edge}, {"close", &style.close}}};
        for (const auto& [name, value] : request["colours"].members()) {
            const auto part = std::ranges::find(parts, name, &std::pair<std::string_view, std::uint32_t*>::first);
            const auto said = value.text().value_or("");
            std::uint32_t colour = 0;
            const auto    digits = said.starts_with('#') ? std::string_view(said).substr(1) : std::string_view{};
            const auto [end, bad] = std::from_chars(digits.data(), digits.data() + digits.size(), colour, 16);
            if (part == parts.end() || digits.size() != 6 || bad != std::errc{} || end != digits.data() + digits.size()) return wrong(std::format("`{}` is no part with a colour \"#rrggbb\"", name));
            *part->second = 0xff000000 | colour;
        }
        desktop_.style(style);
        return answer.result();
    }
    if (operation == "interface.pointer") {
        const auto since = request["since"].integer();
        const bool places = request["places"].boolean().value_or(false);
        const auto now = desktop_.pointer();
        if (!since || static_cast<std::uint64_t>(*since) != version_of(now, places)) {
            answer.data(told(now, places));
            return answer.result();
        }
        const auto most = std::clamp(request["most"].number().value_or(30), 0.0, 60.0);
        waits_.push_back({version_of(now, places), places, std::chrono::steady_clock::now() + std::chrono::microseconds{std::llround(most * 1e6)}, answer.later()});
        return;
    }
    if (operation == "interface.pointers") {
        const auto pictures = request["pictures"];
        std::vector<Desktop::PointerPicture> all;
        for (std::size_t i = 0; i < pictures.size(); ++i) {
            const auto each = pictures[i];
            const auto size = numbers(each["size"], 2), hot = numbers(each["hot"], 2);
            const auto bytes = mlibs::base64::decode(each["base64"].text().value_or(""));
            if (!size || !hot || !bytes || std::ranges::any_of(*size, [](double side) { return side < 1 || side > 256; }) || std::ranges::any_of(*hot, [](double at) { return at < 0; }) || bytes->size() != static_cast<std::size_t>((*size)[0]) * static_cast<std::size_t>((*size)[1]) * 4)
                return wrong("a pointer is {name, size: [width, height], hot: [x, y], base64}, four bytes a pixel, 256 a side at the most");
            Desktop::PointerPicture one{std::string(each["name"].text().value_or("")), static_cast<std::uint32_t>((*size)[0]), static_cast<std::uint32_t>((*size)[1]), static_cast<std::uint32_t>((*hot)[0]), static_cast<std::uint32_t>((*hot)[1]), {}};
            one.pixels.resize(bytes->size() / 4);
            std::memcpy(one.pixels.data(), bytes->data(), bytes->size());
            all.push_back(std::move(one));
        }
        if (!desktop_.pointers(request["scale"].number().value_or(1), std::move(all), request["whole"].boolean().value_or(false), request["moves"].boolean().value_or(false))) return wrong("a pointer has a name, and a point within it");
        return answer.result();
    }
    answer.fail(openas::error_code::not_found, std::format("the interface has no operation `{}`", operation));
}
void InterfaceSubject::poll() {
    if (waits_.empty()) return;
    const auto now = desktop_.pointer();
    const auto moment = std::chrono::steady_clock::now();
    std::erase_if(waits_, [&](Waits& one) {
        if (one.since == version_of(now, one.places) && moment < one.until) return false;
        one.answer.data(told(now, one.places));
        one.answer.result();
        return true;
    });
}
std::optional<std::chrono::steady_clock::time_point> InterfaceSubject::next() const {
    if (waits_.empty()) return std::nullopt;
    return std::ranges::min(waits_, {}, &Waits::until).until;
}

std::shared_ptr<control::Access> access(control::Level level) { return std::make_shared<control::Access>(control::policy_of(level, {})); }

}  // namespace odesk::agent
