module odesk.agent;

import std;
import openas;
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

const Facts::Program* program_of(const Facts& facts, std::uint64_t run) {
    const auto found = std::ranges::find(facts.programs, run, &Facts::Program::run);
    return found == facts.programs.end() ? nullptr : &*found;
}

std::string json(const Facts& facts, const Window& w) {
    const auto* const program = program_of(facts, w.run);
    std::string out = std::format(R"({{"window":{},"title":{},"program":{},"run":{},"workspace":{},"at":{},"as":"{}","shown":{},"focused":{}{})", w.id, json_text(w.title),
                                  json_text(program ? program->name : ""), w.run, w.workspace, rect(w.at), stands(w), w.shown, w.focused, w.held ? R"(,"held":true)" : "");
    // What lies upon it, where there is anything: a dialog, a menu.
    if (w.surfaces.size() > 1)
        out += std::format(R"(,"upon":{})", listed(w.surfaces | std::views::drop(1), [](const Facts::Surface& s) {
            return std::format(R"({{"as":"{}","title":{},"at":{},"focused":{}}})", s.as, json_text(s.title), rect(s.at), s.typed_to);
        }));
    return out + "}";
}

}  // namespace

std::string json(const Facts& facts) {
    // What a person has in front of them, by name: the workspace, and the window that is typed to.
    const auto        current = std::ranges::find(facts.workspaces, true, &Facts::Workspace::current);
    const auto        front = std::ranges::find(facts.windows, true, &Window::focused);
    const auto* const program = front == facts.windows.end() ? nullptr : program_of(facts, front->run);
    return std::format(R"({{"version":{},"view":"{}","screen":[{},{}],"camera":[{},{},{}],"current":{},"front":{},"trusted":{},"dark":{},"stopped":{},"waiting":{},"log":{},"remarks":{},"look_at":{},"workspaces":{},"windows":{},"programs":{},"places":{}}})", facts.version, facts.view, number(facts.screen.width), number(facts.screen.height), number(facts.camera.at.x),
                       number(facts.camera.at.y), number(facts.camera.zoom), current == facts.workspaces.end() ? 0 : current->id,
                       front == facts.windows.end() ? R"({"window":0,"title":"","program":""})"
                                                    : std::format(R"({{"window":{},"title":{},"program":{}}})", front->id, json_text(front->title), json_text(program ? program->name : "")),
                       rect(facts.trusted), facts.dark, facts.stopped, facts.waiting, facts.log, facts.remarks,
                       listed(facts.look_at, [](const Facts::LookAt& l) {
                           return std::format(R"({{"number":{},"who":{},"why":{},"window":{},"at":{},"stays":{}}})", l.number, json_text(l.who), json_text(l.why), l.window, l.at ? rect(*l.at) : "null", l.stays);
                       }),
                       listed(facts.workspaces, [](const Facts::Workspace& w) {
                           return std::format(R"({{"workspace":{},"name":{},"rule":"{}","windows":{},"at":{},"current":{}}})", w.id, json_text(w.name), w.rule, w.windows, rect(w.at), w.current);
                       }),
                       listed(facts.windows, [&](const Window& w) { return json(facts, w); }),
                       listed(facts.programs, [](const Facts::Program& p) {
                           return std::format(R"({{"run":{},"name":{},"actor":{},"confined":{}{}}})", p.run, json_text(p.name), json_text(p.actor), json_text(p.confined), p.speaks.empty() ? std::string() : std::format(R"(,"speaks":{})", json_text(p.speaks)));
                       }),
                       listed(facts.places, [](const Facts::Place& p) { return std::format(R"({{"name":{},"path":{},"actor":{},"role":{}}})", json_text(p.run.name), json_text(p.path), json_text(p.run.actor), json_text(p.run.role)); }));
}

namespace {

std::string base64(std::span<const std::byte> bytes) {
    constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const auto at = [&](std::size_t n) { return i + n < bytes.size() ? std::to_integer<std::uint32_t>(bytes[i + n]) : 0u; };
        const auto all = at(0) << 16 | at(1) << 8 | at(2);
        for (std::size_t n = 0; n < 4; ++n) out += n <= bytes.size() - i ? kDigits[all >> (18 - 6 * n) & 63] : '=';
    }
    return out;
}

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
    return {.name = "desktop", .interface_name = "odesk.desktop@0.1", .capabilities = {.observation = true, .control = true},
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
        std::optional<layout::Rect> region;
        if (window) region = window->at;
        if (const auto given = request["region"]) {
            const auto four = numbers(given, 4);
            if (!four || (*four)[2] <= 0 || (*four)[3] <= 0) return wrong("a region is [x, y, width, height], logical pixels");
            region = layout::Rect{(*four)[0], (*four)[1], (*four)[2], (*four)[3]};
        }
        auto       picture = desktop_.picture(region);
        const auto png = osal::png({.width = static_cast<std::uint32_t>(picture.width), .height = static_cast<std::uint32_t>(picture.height), .pixels = std::move(picture.pixels)});
        if (picture.width <= 0 || picture.height <= 0) return wrong("nothing of the screen is there");
        answer.data(std::format(R"({{"version":{},"width":{},"height":{},"mime":"image/png","base64":"{}"}})", facts.version, picture.width, picture.height, base64(png)));
        return answer.result();
    }
    if (operation == "desktop.request") return requests(*window, request, answer);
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
            return answer.fail(openas::error_code::refused, std::format("workspace {} arranges window {}", window->workspace, window->id), openas::exit_code::failed,
                               std::format(R"([{{"why":"let its workspace leave windows where they are put","request":{{"op":"desktop.workspace","workspace":{0},"rule":"stack"}}}},{{"why":"free it upon the plane","request":{{"op":"desktop.move","window":{1},"workspace":0}}}}])",
                                           window->workspace, window->id));
        return done(place_of(*window), "at", rect({(*at)[0], (*at)[1], (*at)[2], (*at)[3]}), std::format(R"({{"op":"desktop.place","window":{},"at":{}}})", window->id, rect(window->at)));
    }
    if (operation == "desktop.stand") {
        const auto as = request["as"].text().value_or("");
        if (!stand(desktop_, window->id, as)) return wrong("a window is maximized, fullscreen, put_away or placed");
        return done(place_of(*window), "as", json_text(as), std::format(R"({{"op":"desktop.stand","window":{},"as":"{}"}})", window->id, stands(*window)));
    }
    if (operation == "desktop.show") {
        const auto to = request["workspace"].integer();
        desktop_.step_back(false);
        if (!to || !desktop_.show(static_cast<int>(std::clamp<std::int64_t>(*to, 0, 1000)))) return wrong("a workspace is 1 to 9");
        return done("", "shows", std::format("{}", *to), looks_again(facts));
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
        if (text.empty() || text.size() > 2000) return wrong("`text` is the question, at most 2000 bytes");
        if (choices.size() < 2 || choices.size() > 5 || choices.size() != request["choices"].size()) return wrong("`choices` are two to five answers");
        if (!oversight_) return answer.fail(openas::error_code::not_found, "nobody is there to be asked");
        const auto most = std::clamp(request["most"].number().value_or(600), 1.0, 3600.0);
        return oversight_->ask({.actor = request.actor, .text = text, .why = request["why"].text().value_or(""), .choices = std::move(choices),
                                .until = std::chrono::steady_clock::now() + std::chrono::milliseconds{std::llround(most * 1e3)}, .answer = answer.later()});
    }
    if (operation == "desktop.stop" || operation == "desktop.go_on") {
        if (!oversight_) return answer.fail(openas::error_code::not_found, "no agent works here");
        const bool stops = operation == "desktop.stop";
        if (!stops && !request.persons_own()) return answer.fail(openas::error_code::refused, "the person who stopped the agents says when they go on");
        if (oversight_->stopped() != stops) oversight_->stop(stops, openas::short_form(request.actor));
        return done("", "stopped", stops ? "true" : "false", {});
    }
    if (operation == "desktop.input") {
        const auto does = request["does"];
        // All of it is read before any is done.
        std::vector<std::function<void()>> steps;
        double left = 0, top = 0;
        if (window && !window->surfaces.empty()) left = window->surfaces.front().at.x, top = window->surfaces.front().at.y;
        const auto strikes = [&](opensal::keys::Stroke stroke, std::uint32_t modifiers) {
            steps.push_back([this, stroke, modifiers] {
                constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 4> kHeld{{{opensal::mod::ctrl, 29}, {opensal::mod::shift, 42}, {opensal::mod::alt, 56}, {opensal::mod::super, 125}}};
                const auto held = modifiers | (stroke.shift ? opensal::mod::shift : 0);
                for (const auto& [mod, code] : kHeld)
                    if (held & mod) desktop_.strikes(code, true);
                desktop_.strikes(stroke.code, true), desktop_.strikes(stroke.code, false);
                for (const auto& [mod, code] : kHeld | std::views::reverse)
                    if (held & mod) desktop_.strikes(code, false);
            });
        };
        for (std::size_t i = 0; i < does.size(); ++i) {
            const auto one = does[i];
            if (const auto to = one["point"]) {
                const auto two = numbers(to, 2);
                if (!two) return wrong("a point is [x, y]");
                steps.push_back([this, x = left + (*two)[0], y = top + (*two)[1]] { desktop_.points(x, y); });
            } else if (const auto button = one["press"].text()) {
                const auto code = *button == "left" ? opensal::button::left : *button == "right" ? opensal::button::right : *button == "middle" ? opensal::button::middle : 0;
                if (!code) return wrong("a press is of `left`, `right` or `middle`");
                for (auto times = std::clamp<std::int64_t>(one["times"].integer().value_or(1), 1, 3); times > 0; --times)
                    steps.push_back([this, code] { desktop_.presses(code, true), desktop_.presses(code, false); });
            } else if (const auto key = one["key"].text()) {
                const auto chord = opensal::keys::chord_of(*key);
                const auto stroke = chord ? opensal::keys::stroke_of(chord->symbol) : std::nullopt;
                if (!stroke) return wrong(std::format("`{}` is no key: `Ctrl+S`, `F5`, `Left`, `a`", *key));
                strikes(*stroke, chord->modifiers);
            } else if (const auto text = one["text"].text()) steps.push_back([this, words = std::string(*text)] { desktop_.writes(words); });
            else return wrong(std::format("step {} is none of `point`, `press`, `key`, `text`", i));
        }
        if (steps.empty()) return wrong("`does` is a list of steps");
        if (window) desktop_.focus(window->id);
        for (const auto& step : steps) step();
        return done(window ? place_of(*window) : std::string(), "input", std::format("{}", steps.size()), "");
    }
    answer.fail(openas::error_code::not_found, std::format("the desktop has no operation `{}`", operation));
}

// ── a program asked in its own words ──

namespace {

constexpr auto kPatience = std::chrono::seconds{30};     // for a program to answer
constexpr auto kIdle = std::chrono::minutes{5};          // a conversation nobody uses is ended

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

void DesktopSubject::requests(const Window& window, const Request& request, Answer& answer) {
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    const auto says = request["says"];
    if (!says.is_object() || !says["op"].is_string()) return wrong(R"(`says` is a request of the program's protocol: {"op":"describe"})");
    if (says["actor"] || says["id"]) return wrong("who asks, and the request's number, are said by the desktop");
    const auto& actor = request.actor;
    const auto  who = openas::short_form(actor);
    auto        found = std::ranges::find_if(conversations_, [&](const auto& one) { return one->run == window.run && one->who == who && !one->inbox->over(); });
    if (found == conversations_.end()) {
        auto end = desktop_.read(window.run, who, may_of(oversight_ ? oversight_->most(actor) : openas::Effect::external));
        if (!end)
            return answer.fail(openas::error_code::not_found, end.error(), openas::exit_code::failed,
                               std::format(R"([{{"why":"look at what it shows","request":{{"op":"desktop.picture","window":{}}}}}])", window.id));
        auto made = std::make_unique<Conversation>();
        made->run = window.run, made->who = who, made->end = *std::move(end);
        made->inbox = std::make_unique<osal::link::Inbox>(made->end, [&desktop = desktop_] { desktop.wake(); });
        conversations_.push_back(std::move(made));
        found = std::prev(conversations_.end());
    }
    Conversation& conversation = **found;
    const auto    number = ++conversation.last;
    std::string   line = says.dump();
    line = std::format(R"({{"id":{},)", number) + line.substr(1) + "\n";
    for (std::string_view left = line; !left.empty(); left.remove_prefix(std::min(left.size(), osal::link::End::kMostBytes)))
        if (!conversation.end->send(std::as_bytes(std::span(left.substr(0, osal::link::End::kMostBytes))))) return answer.fail(openas::error_code::failed, "the program is gone");
    conversation.used = std::chrono::steady_clock::now();
    conversation.asked.push_back({.number = number, .records = {}, .until = conversation.used + kPatience, .answer = answer.later()});
}

// What a program answered, each record with the request it is of; the last of a request is its result.
void DesktopSubject::hears(Conversation& conversation) {
    while (const auto received = conversation.inbox->next()) conversation.rest.append(reinterpret_cast<const char*>(received->bytes.data()), received->bytes.size());
    std::size_t from = 0;
    for (auto end = conversation.rest.find('\n'); end != std::string::npos; from = end + 1, end = conversation.rest.find('\n', from)) {
        const std::string line = conversation.rest.substr(from, end - from);
        const auto        record = mlibs::json::Document::parse(line, "a program's answer");
        if (!record || !record->root().is_object()) continue;
        const auto asked = std::ranges::find(conversation.asked, static_cast<std::uint64_t>(record->root()["re"].integer().value_or(0)), &Conversation::Asked::number);
        if (asked == conversation.asked.end()) continue;
        asked->records += (asked->records.empty() ? "" : ",") + line;
        if (record->root()["kind"].text().value_or("") != "result") continue;
        asked->answer.data(std::format(R"({{"run":{},"answers":[{}]}})", conversation.run, asked->records));
        asked->answer.result();
        conversation.asked.erase(asked);
    }
    conversation.rest.erase(0, from);
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(conversation.asked, [&](Conversation::Asked& one) {
        if (!conversation.inbox->over() && now < one.until) return false;
        one.answer.fail(conversation.inbox->over() ? openas::error_code::failed : openas::error_code::timeout, conversation.inbox->over() ? "the program ended the conversation" : "the program does not answer");
        return true;
    });
}

void DesktopSubject::poll() {
    for (const auto& one : conversations_) hears(*one);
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
std::optional<std::chrono::steady_clock::time_point> DesktopSubject::next() const {
    std::optional<std::chrono::steady_clock::time_point> first;
    const auto by = [&](std::chrono::steady_clock::time_point until) { first = first ? std::min(*first, until) : until; };
    for (const auto& one : waits_) by(one.until);
    for (const auto& one : conversations_)
        for (const auto& asked : one->asked) by(asked.until);
    return first;
}

// ── the interface ──

InterfaceSubject::InterfaceSubject(Desktop& desktop)
    : Carded{{.name = "interface", .interface_name = "odesk.interface@0.1", .capabilities = {.observation = false, .control = true}, .operations = interface_catalog::catalog,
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
    answer.fail(openas::error_code::not_found, std::format("the interface has no operation `{}`", operation));
}

std::shared_ptr<control::Access> access(control::Level level) { return std::make_shared<control::Access>(control::policy_of(level, {})); }

}  // namespace odesk::agent
