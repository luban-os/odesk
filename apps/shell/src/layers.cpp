module odesk.shell;

import std;
import odesk.client;
import meng.agent;
import meng.agent.control;
import mlibs.layout;
import mlibs.quote;
import mrender.vector;
import openas;
import omui.theme;
import omui.theme.compact;
import omui.theme.default_theme;
import omui.theme.neutral;
import omui.ui.base;
import omui.ui.palette;
import omui.viewdoc;
import workbench.view;

namespace odesk::shell {

namespace {

using omui::Element;
using omui::Row;
using omui::Value;

constexpr std::array<std::string_view, 7> kLists{"windows", "workspaces", "programs", "agents", "log", "past", "notices"};

constexpr auto kWhole = mlibs::layout::Length::percent(100);

// "#rrggbb" of a theme's colour.
std::string hex(const omui::Color& colour) {
    const auto part = [](float each) { return static_cast<int>(std::lround(std::clamp(each, 0.0f, 1.0f) * 255)); };
    return std::format("#{:02x}{:02x}{:02x}", part(colour.r), part(colour.g), part(colour.b));
}
std::string text_of(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one ? std::string(one->as_string()) : std::string{};
}

double number_of(const Value& value, std::string_view key) {
    const auto* const one = value.get(key);
    return one ? one->as_double() : 0;
}

}  // namespace

struct Interface::State {
    // A view of a plugin's at a place: its document, read again when its plugin's code is another.
    struct Shown {
        std::string               plugin, place, id, file;
        std::uint64_t             code { 0 };
        omui::Signal<std::string> document = omui::signal(std::string{});
    };

    omui::Runtime&         ground;
    omui::Runtime&         over;
    Options                options;
    workbench::PluginHost  plugins;
    Desk*                  desk { nullptr };
    Facts                  facts;
    Ways                   ways;
    bool                   drew { false };            // some window is drawn where the facts do not have it
    std::vector<std::string> troubles;
    std::size_t            noticed { 0 };
    std::vector<Row>       notices;                   // what went wrong, for as long as it takes to read
    std::vector<std::unique_ptr<Shown>> shown;

    // An empty desktop, until it has said what is there.
    omui::Signal<Value>       state = omui::signal<Value>(omui::parse_json(R"({"version":0,"view":"workspace","screen":[0,0],"current":1,"front":{"window":0,"title":"","program":""}})").value_or(Value{}));
    omui::Signal<Value>       time = omui::signal<Value>(Value{}.set("hours", 0).set("minutes", 0).set("text", std::string{}));
    omui::Signal<Value>       open = omui::signal<Value>(Value(std::string{}));
    omui::Signal<Value>       room = omui::signal<Value>(Value{}.set("start", 0).set("end", 0));
    omui::Signal<Value>       then = omui::signal<Value>(moment_of(0, 0));
    std::vector<Value>        done;                   // `desktop.log`, the latest last
    std::uint64_t             read { 0 };             // its last number
    std::vector<Value>        moments;                // `desktop.past`, while the view that shows it is open
    std::size_t               looked { 0 };           // which of them
    bool                      plays { false };
    omui::Signal<std::uint64_t> places = omui::signal<std::uint64_t>(0);    // another when what stands at them is
    omui::Signal<std::uint64_t> moved = omui::signal<std::uint64_t>(0);     // another when windows set out

    State(omui::Runtime& ground, omui::Runtime& over, Options given)
        : ground{ground}, over{over}, options{std::move(given)}, plugins{workbench::HostOptions{.product = "odesk", .gives = {std::string(workbench::workbench_interface), "desk@1"}}} {}

    void trouble(std::string what) {
        const auto id = std::format("notice-{}", ++noticed);
        notices.push_back({id, notice_of(id, what, "danger")});
        if (notices.size() > 5) notices.erase(notices.begin());
        troubles.push_back(std::move(what));
        shows_notices();
        over.ambient_after(omui::seconds(8), [this, id] { dismisses(id); });
    }
    static Value notice_of(std::string id, std::string text, std::string tone) {
        return Value{}.set("id", std::move(id)).set("text", std::move(text)).set("tone", std::move(tone)).set("name", std::string{}).set("participant", 0).set("window", 0).set("number", 0);
    }
    // What agents ask the person to look at, then what went wrong.
    void shows_notices() {
        std::vector<Row> all;
        each_look_at([&](const Value& one) {
            const auto id = std::format("look-at-{}", static_cast<std::int64_t>(number_of(one, "number")));
            const auto who = text_of(one, "who");
            all.push_back({id, notice_of(id, text_of(one, "why"), "text").set("name", name_of(who)).set("participant", participant_of(who)).set("window", static_cast<std::int64_t>(number_of(one, "window"))).set("number", static_cast<std::int64_t>(number_of(one, "number")))});
        });
        all.append_range(notices);
        put("notices", all);
    }
    void dismisses(std::string_view id) {
        if (std::erase_if(notices, [&](const Row& each) { return each.key == id; })) return shows_notices();
        if (constexpr std::string_view kLookAt = "look-at-"; desk && id.starts_with(kLookAt)) desk->ask(std::format(R"({{"op":"desktop.looked","number":{}}})", id.substr(kLookAt.size())));
    }
    // To the window a notice is about; it was looked at then.
    void goes_there(std::string_view id) {
        each_look_at([&](const Value& one) {
            const auto window = static_cast<std::int64_t>(number_of(one, "window"));
            if (window > 0 && id == std::format("look-at-{}", static_cast<std::int64_t>(number_of(one, "number")))) asks("desktop.focus", Value{}.set("window", window));
        });
        dismisses(id);
    }
    void each_look_at(const auto& does) const {
        if (const auto* const all = facts.all.get("look_at"); all && all->list())
            for (const auto& each : *all->list()) does(each);
    }
    // One who has a place here, by who they are: their name, and the number that is their colour everywhere.
    const Value* place_of(std::string_view actor) const {
        const auto* const all = facts.all.get("places");
        if (!all || !all->list()) return nullptr;
        const auto found = std::ranges::find(*all->list(), actor, [](const Value& one) { return text_of(one, "actor"); });
        return found == all->list()->end() ? nullptr : &*found;
    }
    std::string name_of(std::string_view actor) const {
        const auto* const place = place_of(actor);
        return place ? text_of(*place, "name") : std::string(actor);
    }
    std::int64_t participant_of(std::string_view actor) const {
        const auto* const place = place_of(actor);
        return place ? std::ranges::count_if(facts.all.get("places")->list()->data(), place, [](const Value& one) { return text_of(one, "actor").starts_with("agent:"); }) : 0;
    }
    // A list's rows in both layers, where they are others.
    void put(std::string_view name, const std::vector<Row>& rows) {
        for (auto* const runtime : {&ground, &over}) {
            omui::Model& model = runtime->model(std::string(name));
            if (std::ranges::equal(model.rows(), rows, [](const Row& one, const Row& other) { return one.key == other.key && one.fields == other.fields; })) continue;
            omui::batch([&] {
                model.clear();
                if (const auto kept = model.push(rows); !kept) troubles.push_back(std::format("`{}`: {}", name, kept.error().text()));
            });
        }
    }

    // ── what is asked ──

    // `answered`: what cannot be taken back was asked about here, and they said yes (openas §3.2).
    void asks(std::string_view operation, Value args, bool answered = false) {
        if (!desk) return;
        if (answered) args.set("answer", std::string("yes"));
        const std::string given = args.map() ? args.json() : std::string("{}");
        if (standing(std::string(open.peek().as_string()), "find")) opens({});    // found, and done
        std::string       line = given.size() > 2 ? std::format(R"({{"op":{},{})", mlibs::quote::json(operation), given.substr(1)) : std::format(R"({{"op":{}}})", mlibs::quote::json(operation));
        desk->ask(std::move(line), [this](const Answer& answer) {
            if (!answer.done) trouble(answer.error.empty() ? std::string("the desktop did not do it") : answer.error);
        });
    }
    void remarks(std::int64_t window, const std::string& text) {
        if (!desk || text.empty()) return;
        opens({});
        desk->ask(std::format(R"({{"op":"annotate","subject":"desktop","at":"{}","text":{}}})", window ? std::format("window/{}", window) : std::string{}, mlibs::quote::json(text)), [this](const Answer& answer) {
            if (!answer.done) trouble(answer.error);
        });
    }
    [[nodiscard]] bool standing(std::string_view id, std::string_view place) const {
        return !id.empty() && std::ranges::any_of(shown, [&](const auto& one) { return one->id == id && one->place == place; });
    }
    void opens(std::string view) {
        if (open.peek().as_string() == view) view.clear();
        open.set(Value(view));
        plays = false, moments.clear(), looked = 0;
        if (looks_back()) reads_past();
        if (desk) desk->ask(std::format(R"({{"op":"interface.type","on":{}}})", !view.empty()));
    }
    // The desktop's operations as verbs: a person's hand on a view asks what an agent's request does.
    void give_verbs(omui::Runtime& runtime) {
        for (const auto& entry : desktop_catalog::catalog) {
            omui::VerbDesc what = omui::verb_of(entry, std::string(entry.operation.effect == openas::Effect::read || entry.operation.effect == openas::Effect::reversible ? "" : entry.summary));
            what.person = true;
            const std::string name(entry.operation.name);
            const bool        asks_first = entry.operation.effect == openas::Effect::irreversible || entry.operation.effect == openas::Effect::external;
            if (const auto added = runtime.verbs().add(std::move(what), [this, name, asks_first](const Value& args) -> omui::VerbResult { return asks(name, args, asks_first), Value{}; }); !added) trouble(added.error().text());
        }
        (void)runtime.verbs().add({.name = "interface.open", .summary = "Open a view of the interface, or shut it where it is open", .effect = omui::Effect::reversible, .answer = {}, .args = {{"view", "string"}}, .person = true},
                                  [this](const Value& args) -> omui::VerbResult { return opens(text_of(args, "view")), Value{}; });
        (void)runtime.verbs().add({.name = "interface.moment", .summary = "Look at the desktop as it was at one of the moments that are kept", .effect = omui::Effect::reversible, .answer = {}, .args = {{"to", "number"}}, .person = true},
                                  [this](const Value& args) -> omui::VerbResult { return plays = false, looks_at(static_cast<std::size_t>(std::max(0.0, number_of(args, "to")))), Value{}; });
        (void)runtime.verbs().add({.name = "interface.play", .summary = "Go on from the moment looked at to the last, or stop there", .effect = omui::Effect::reversible, .answer = {}, .args = {}, .person = true},
                                  [this](const Value&) -> omui::VerbResult {
                                      plays = !plays;
                                      looks_at(plays && looked + 1 >= moments.size() ? 0 : looked);
                                      return plays_on(), Value{};
                                  });
        (void)runtime.verbs().add({.name = "interface.dismiss", .summary = "Put a notice away", .effect = omui::Effect::reversible, .answer = {}, .args = {{"id", "string"}}, .person = true},
                                  [this](const Value& args) -> omui::VerbResult { return dismisses(text_of(args, "id")), Value{}; });
        (void)runtime.verbs().add({.name = "interface.go_there", .summary = "Go to the window a notice is about, and put the notice away", .effect = omui::Effect::reversible, .answer = {}, .args = {{"id", "string"}}, .person = true},
                                  [this](const Value& args) -> omui::VerbResult { return goes_there(text_of(args, "id")), Value{}; });
        (void)runtime.verbs().add({.name = "interface.close", .summary = "Shut the view that is open", .effect = omui::Effect::reversible, .answer = {}, .args = {}, .person = true},
                                  [this](const Value&) -> omui::VerbResult { return opens({}), Value{}; });
    }

    // What `find` finds: every window by its name, the workspaces, and all the desktop can do.
    void finds() {
        auto& set = omui::palette::command_set("desktop");
        const auto asks_it = [this](const omui::palette::Call& call) -> omui::palette::Outcome { return asks(call.operation, call.args, call.answer == "yes"), omui::palette::Outcome{}; };
        if (std::ranges::none_of(set.commands(), [](const auto& command) { return command.source == "desktop"; })) set.add_catalog("desktop", desktop_catalog::catalog, asks_it);
        set.remove("windows"), set.remove("remarks");
        // Something said to whoever works here, at the window in front; they find it among the desktop's remarks.
        const auto* const front = facts.all.get("front");
        const auto        window = front ? static_cast<std::int64_t>(number_of(*front, "window")) : 0;
        set.add({.id = "remark", .source = "remarks", .operation = "remark", .title = window ? omui::translate("find.remark", Value{}.set("window", text_of(*front, "title"))) : omui::translate("find.remark.desktop", Value{}), .keywords = "agent remark note tell say", .params = {{.name = "text", .type = "string", .doc = omui::translate("find.remark.text", Value{}), .values = {}}}, .effect = omui::Effect::reversible},
                [this, window](const omui::palette::Call& call) -> omui::palette::Outcome { return remarks(window, text_of(call.args, "text")), omui::palette::Outcome{}; });
        const auto* const all = facts.all.get("windows");
        if (!all || !all->list()) return;
        for (const auto& each : *all->list()) {
            const auto number = each.get("window")->as_int();
            set.add({.id = std::format("window.{}", number), .source = "windows", .operation = "desktop.focus", .title = text_of(each, "title"), .keywords = text_of(each, "program"), .params = {}, .effect = omui::Effect::reversible},
                    [this, number](const omui::palette::Call&) -> omui::palette::Outcome { return asks("desktop.focus", Value{}.set("window", number)), omui::palette::Outcome{}; });
        }
    }

    // ── the plugins and where they stand ──

    void find_plugins() {
        for (const auto& directory : options.plugins)
            for (const auto& problem : plugins.discover(directory)) trouble(problem.text());
        std::vector<std::string> names;
        for (const auto* const each : plugins.plugins()) names.push_back(each->manifest.name);
        for (const auto& name : names) {
            if (const auto enabled = plugins.enable(name); !enabled) trouble(enabled.error());
            else if (const auto active = plugins.activate(name); !active) trouble(active.error());
        }
        workbench::speak(plugins);
        for (const auto* const each : plugins.plugins()) {
            if (each->state != workbench::PluginState::active) continue;
            const auto stands = [&](std::string place, std::string id, const std::string& file) {
                auto one = std::make_unique<Shown>(each->manifest.name, std::move(place), std::move(id), file, each->code);
                auto text = workbench::read_view(each->directory / file);
                if (!text) return trouble(std::format("`{}`: {}", each->manifest.name, text.error()));
                one->document.set(*std::move(text));
                shown.push_back(std::move(one));
            };
            if (!each->manifest.bar.empty()) stands("bar", each->manifest.name, each->manifest.bar);
            for (const auto& view : each->manifest.desk) stands(view.place, view.id, view.view);
        }
        places.set(places.peek() + 1);
    }
    Element placed(const Shown& one) {
        omui::viewdoc::PlacedOptions how{.load = {.file = one.file,
                                                  .provide = [this](std::string_view name) -> std::optional<omui::Signal<Value>> {
                                                      if (name == "state") return state;
                                                      if (name == "time") return time;
                                                      if (name == "open") return open;
                                                      if (name == "room") return room;
                                                      if (name == "then") return then;
                                                      return std::nullopt;
                                                  }},
                                         .models = std::vector<std::string>{kLists.begin(), kLists.end()},
                                         .refused = [this, plugin = one.plugin, file = one.file](const std::vector<omui::viewdoc::Diagnostic>& what) { trouble(std::format("`{}`: {}", plugin, workbench::said_of(what, file))); }};
        auto shows = omui::viewdoc::placed(one.document, std::move(how));
        shows.prop("pointer_events", omui::Prop<std::string>(std::string("children")));       // where it draws nothing, what lies beneath is pressed
        return shows;
    }
    std::vector<Element> all_at(std::string_view place, std::string_view id = {}) {
        std::vector<Element> out;
        for (const auto& each : shown)
            if (each->place == place && (id.empty() || each->id == id)) out.push_back(placed(*each));
        return out;
    }

    // ── the layers ──

    // Draws nothing: at each frame in which windows are on their way it says where they are.
    Element ways_frames() {
        auto frames = omui::painter({.width = 1.0f, .height = 1.0f, .paint = [this](omui::PaintContext& ctx) {
            (void)moved.get();
            const double now = ctx.services.now().count();
            const auto   where = ways.at(now);
            if (desk && (!where.empty() || drew)) desk->present(facts.version, where);
            drew = !where.empty();
            if (ways.moving(now)) ctx.services.moving(ctx.node), ctx.services.invalidate_paint(ctx.node);
        }});
        frames.shows = [this](const omui::Showing& what) { return drawn(what); };
        return frames;
    }
    // What agents ask the person to look at, outlined in the colour of who asks.
    Element outlines() {
        return omui::painter({.id = "look_at", .width = kWhole, .height = kWhole, .paint = [this](omui::PaintContext& ctx) {
            (void)moved.get();
            each_look_at([&](const Value& one) {
                const auto window = static_cast<std::uint64_t>(number_of(one, "window"));
                const auto place = window ? drawn_at(window) : std::optional{omui::Rect{0, 0, ctx.size.width, ctx.size.height}};
                if (!place) return;
                auto at = *place;
                if (const auto* const part = one.get("at"); part && part->list() && part->list()->size() == 4) {
                    const auto four = [&](std::size_t n) { return static_cast<float>((*part->list())[n].as_double()); };
                    at = {at.x + four(0), at.y + four(1), four(2), four(3)};
                }
                ctx.list.stroke_round_rect({at.x + 1.5f, at.y + 1.5f, at.width - 3, at.height - 3}, omui::CornerRadii::all(6), 3, mrender::Paint::solid(omui::agent_ink(ctx.theme, static_cast<std::size_t>(participant_of(text_of(one, "who"))))));
            });
            if (ways.moving(ctx.services.now().count())) ctx.services.invalidate_paint(ctx.node);
        }});
    }
    Element upper() {
        return omui::stack({.id = "over", .width = kWhole, .height = kWhole},
                           {ways_frames(), outlines(),
                            omui::column({.id = "over.page", .width = kWhole, .height = kWhole},
                                         {omui::column({.id = "bar", .width = kWhole, .height = static_cast<float>(options.bar), .shrink = 0.0f}, {omui::dynamic([this] { return (void)places.get(), omui::untracked([&] { return all_at("bar"); }); })}),
                                          omui::stack({.id = "views", .width = kWhole, .min_height = 0.0f, .grow = 1.0f},
                                                      {omui::dynamic([this] {
                                                           const auto which = std::string(open.get().as_string());
                                                           (void)places.get();
                                                           return omui::untracked([&] {
                                                               if (which.empty()) return std::vector<Element>{};
                                                               auto out = all_at("find", which);
                                                               out.append_range(all_at("views", which));
                                                               return out;
                                                           });
                                                       }),
                                                       omui::dynamic([this] { return (void)places.get(), omui::untracked([&] { return all_at("notices"); }); })})})});
    }
    Element lower() {
        return omui::stack({.id = "ground", .width = kWhole, .height = kWhole}, {omui::dynamic([this] { return (void)places.get(), omui::untracked([&] { return all_at("ground"); }); })});
    }

    // ── what is so ──

    void told(Facts now) {
        ways.less_motion(over.less_motion());
        ways.told(now, over.now().count());
        facts = std::move(now);
        if (const auto* const dark = facts.all.get("dark"); dark && dark->as_bool() != coloured_dark) follows_theme(dark->as_bool(), 40);
        // Said even where nothing moves: these facts are taken.
        if (desk) desk->present(facts.version, ways.at(over.now().count()));
        drew = true;
        moved.set(moved.peek() + 1);
        finds();
        omui::batch([&] {
            state.set(facts.all);
            const auto* const kept = facts.all.get("trusted");
            const auto* const four = kept ? kept->list() : nullptr;
            room.set(Value{}.set("start", four && four->size() == 4 ? (*four)[2].as_double() : 0.0).set("end", 0));
            for (const auto& [name, key] : {std::pair{"windows", "window"}, {"workspaces", "workspace"}, {"programs", "run"}}) {
                std::vector<Row> rows;
                if (const auto* const all = facts.all.get(name); all && all->list())
                    for (const auto& each : *all->list())
                        if (const auto* const number = each.get(key)) rows.push_back({std::format("{}-{}", key, number->as_int()), each});
                put(name, rows);
            }
            shows_agents(), shows_notices();
        });
        if (const auto log = static_cast<std::uint64_t>(number_of(facts.all, "log")); log != asked_log) asked_log = log, reads_log();
        if (looks_back()) reads_past();
    }
    // Those a place is kept for: each its number, by which it has its colour everywhere, and what it did last.
    void shows_agents() {
        std::vector<Row> agents;
        const auto*      all = facts.all.get("places");
        const auto*      windows = facts.all.get("windows");
        for (const auto& each : all && all->list() ? *all->list() : std::vector<Value>{}) {
            const auto actor = text_of(each, "actor");
            if (!actor.starts_with("agent:")) continue;
            const auto name = text_of(each, "name");
            const auto last = std::ranges::find(done | std::views::reverse, actor, [](const Value& one) { return text_of(one, "actor"); });
            std::int64_t of = 0;
            if (windows && windows->list()) of = std::ranges::count(*windows->list(), name, [](const Value& one) { return text_of(one, "program"); });
            const bool did = last != done.rend();
            agents.push_back({std::format("agent-{}", agents.size()), Value{}.set("name", name).set("actor", actor).set("role", text_of(each, "role")).set("number", static_cast<std::int64_t>(agents.size())).set("windows", of)
                                         .set("last", did ? text_of(*last, "words") : std::string{}).set("done", !did || text_of(*last, "outcome") == "needs-answer" || (last->get("done") && last->get("done")->as_bool())).set("when", did ? text_of(*last, "when") : std::string{})});
        }
        put("agents", agents);
    }

    // An agent's act as it is done: its pointer goes to the window it is about, and the window answers (workbench.view).
    bool first_read { false };
    void seen_done(const Value& what) {
        using meng::agent::ActKind;
        auto* const acts = over.kernel_books().acts.get();
        auto* const presence = over.kernel_books().presence.get();
        const auto  actor = text_of(what, "actor");
        if (!acts || !presence || !actor.starts_with("agent:")) return;
        constexpr std::array<std::pair<std::string_view, ActKind>, 10> kinds{{{"desktop.focus", ActKind::select}, {"desktop.show", ActKind::select}, {"desktop.move", ActKind::move}, {"desktop.place", ActKind::move}, {"desktop.stand", ActKind::set},
                                                                             {"desktop.workspace", ActKind::set}, {"desktop.close", ActKind::remove}, {"desktop.dismiss", ActKind::remove}, {"desktop.input", ActKind::run}, {"desktop.pointed", ActKind::look}}};
        const auto operation = text_of(what, "operation");
        const auto kind = std::ranges::find(kinds, operation, &std::pair<std::string_view, ActKind>::first);
        const bool well = what.get("done") && what.get("done")->as_bool();
        const auto window = static_cast<std::int64_t>(number_of(what, "window"));
        const double now = over.now().count();
        presence->come(actor, now);
        meng::agent::Act act{.actor = actor, .kind = text_of(what, "outcome") == "needs-answer" ? ActKind::ask : !well ? ActKind::refuse : kind == kinds.end() ? ActKind::look : kind->second, .operation = operation, .targets = {}, .text = text_of(what, "words"), .at = now};
        if (window > 0) act.targets.push_back({"desktop", std::format("window/{}", window)});
        act.number = acts->begin(act), act.ended = now;
        acts->end(act);
    }
    // Where a window is drawn now, for who marks something at it.
    std::optional<omui::Rect> drawn(const omui::Showing& what) const {
        if (what.target.subject != "desktop" || !what.target.at.starts_with("window/")) return std::nullopt;
        std::uint64_t id = 0;
        const auto    digits = std::string_view(what.target.at).substr(7);
        std::from_chars(digits.data(), digits.data() + digits.size(), id);
        return drawn_at(id);
    }
    std::optional<omui::Rect> drawn_at(std::uint64_t id) const {
        const auto rect_of = [](const Rect& r) { return omui::Rect{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.width), static_cast<float>(r.height)}; };
        for (const auto& each : ways.at(over.now().count()))
            if (each.window == id) return rect_of(each.at);
        for (const auto& each : facts.windows)
            if (each.id == id && each.shown) return rect_of(each.at);
        return std::nullopt;
    }

    // ── what was ──

    std::uint64_t asked_log { 0 };
    std::string   time_text(double at, bool seconds = false) const {
        const auto here = options.local(static_cast<std::int64_t>(at));
        const std::chrono::hh_mm_ss clock{std::chrono::seconds{((here % 86400) + 86400) % 86400}};
        return seconds ? std::format("{:02}:{:02}:{:02}", clock.hours().count(), clock.minutes().count(), clock.seconds().count()) : std::format("{:02}:{:02}", clock.hours().count(), clock.minutes().count());
    }
    void reads_log() {
        if (!desk) return;
        desk->ask(std::format(R"({{"op":"desktop.log","since":{},"most":200}})", read), [this](const Answer& answer) {
            const auto* const all = answer.data.get("log");
            if (!answer.done || !all || !all->list()) return;
            read = std::max(read, static_cast<std::uint64_t>(number_of(answer.data, "last")));
            const bool from_now = !done.empty() || first_read;           // what was done before it came is not shown again
            first_read = true;
            for (Value each : *all->list()) {
                each.set("when", time_text(number_of(each, "at")));
                if (from_now) seen_done(each);
                done.push_back(std::move(each));
            }
            if (done.size() > 200) done.erase(done.begin(), done.end() - 200);
            std::vector<Row> rows;
            for (const auto& each : done | std::views::reverse) rows.push_back({std::format("done-{}", static_cast<std::int64_t>(number_of(each, "number"))), each});
            omui::batch([&] { put("log", rows), shows_agents(); });
        });
    }
    static Value moment_of(std::int64_t index, std::int64_t count) { return Value{}.set("index", index).set("count", count).set("text", std::string{}).set("words", std::string{}).set("name", std::string{}).set("plays", false); }
    [[nodiscard]] bool looks_back() const { return standing(std::string(open.peek().as_string()), "views") && open.peek().as_string() == std::string_view{"replay"}; }
    void reads_past() {
        if (!desk) return;
        desk->ask(R"({"op":"desktop.past"})", [this](const Answer& answer) {
            const auto* const all = answer.data.get("moments");
            if (!answer.done || !all || !all->list()) return;
            const bool at_the_end = moments.empty() || looked + 1 >= moments.size();
            const auto version = looked < moments.size() ? number_of(moments[looked], "version") : 0;
            moments = *all->list();
            // The first are dropped as others come: the one that is looked at stays the one.
            const auto same = std::ranges::find(moments, version, [](const Value& one) { return number_of(one, "version"); });
            looks_at(at_the_end || same == moments.end() ? moments.size() - 1 : static_cast<std::size_t>(same - moments.begin()));
        });
    }
    void looks_at(std::size_t index) {
        if (moments.empty()) return;
        looked = std::min(index, moments.size() - 1);
        const auto& moment = moments[looked];
        const auto  log = number_of(moment, "log");
        const auto  what = std::ranges::find(done, log, [](const Value& one) { return number_of(one, "number"); });
        const bool  fresh = looked == 0 || number_of(moments[looked - 1], "log") != log;    // done then, not before
        then.set(moment_of(static_cast<std::int64_t>(looked), static_cast<std::int64_t>(moments.size())).set("text", time_text(number_of(moment, "at"), true)).set("words", fresh && what != done.end() ? text_of(*what, "words") : std::string{})
                     .set("name", fresh && what != done.end() ? text_of(*what, "name") : std::string{}).set("plays", plays));
        desk->ask(std::format(R"({{"op":"desktop.past","version":{}}})", static_cast<std::uint64_t>(number_of(moment, "version"))), [this, index = looked](const Answer& answer) {
            if (!answer.done || index != looked) return;
            const auto* const screen = answer.data.get("screen");
            const auto* const windows = answer.data.get("windows");
            if (!screen || !screen->list() || screen->list()->size() != 2 || !windows || !windows->list()) return;
            const double wide = std::max(1.0, (*screen->list())[0].as_double()), high = std::max(1.0, (*screen->list())[1].as_double());
            std::vector<Row> rows;
            for (Value each : *windows->list()) {
                const auto* const at = each.get("at");
                if (!at || !at->list() || at->list()->size() != 4 || !each.get("shown") || !each.get("shown")->as_bool()) continue;
                const auto part = [&](std::size_t n, double of) { return std::round((*at->list())[n].as_double() / of * 10000) / 100; };
                const double left = part(0, wide), top = part(1, high), across = part(2, wide), down = part(3, high);
                each.set("left", left).set("top", top).set("across", across).set("down", down);
                rows.push_back({std::format("then-{}", static_cast<std::int64_t>(number_of(each, "window"))), each});
            }
            put("past", rows);
        });
    }
    // Each moment as long as it was, but none longer than a second and a half, and four times as fast.
    void plays_on() {
        if (!plays) return;
        if (!looks_back() || looked + 1 >= moments.size()) return plays = false, looks_at(looked);
        const double takes = std::clamp((number_of(moments[looked + 1], "at") - number_of(moments[looked], "at")) / 4, 0.25, 1.5);
        over.ambient_after(omui::seconds(takes), [this] {
            if (!plays) return;
            looks_at(looked + 1), plays_on();
        });
    }

    void tells_time() {
        const auto now = options.clock();
        const auto here = options.local(now);
        const std::chrono::hh_mm_ss clock{std::chrono::seconds{((here % 86400) + 86400) % 86400}};
        time.set(Value{}.set("hours", static_cast<std::int64_t>(clock.hours().count())).set("minutes", static_cast<std::int64_t>(clock.minutes().count())).set("text", time_text(static_cast<double>(now))));
        over.ambient_after(omui::seconds(60 - static_cast<double>(clock.seconds().count()) + 0.05), [this] { tells_time(); });
    }
    void dress() {
        for (const auto add : {omui::themes::add_default, omui::themes::add_compact, omui::themes::add_neutral})
            if (const auto added = add(); !added) trouble(added.error().front().text());
        const std::array<std::string, 2> layers{"neutral", "compact"};
        for (auto* const runtime : {&ground, &over})
            if (const auto put = omui::theme::apply(*runtime, layers); !put) trouble(put.error().text());
    }
    // What the desktop draws by itself, in the colours of what is drawn here.
    bool coloured_dark { false };
    // The desktop light or dark is told to every program, and so to this one's windows; once their theme is the other, the
    // core's colours are too.
    void follows_theme(bool dark, int looks) {
        if (over.theme().dark == dark) return coloured_dark = dark, colours();
        if (looks > 0) over.ambient_after(omui::seconds(0.05), [this, dark, looks] { follows_theme(dark, looks - 1); });
    }
    void colours() {
        const omui::Theme& theme = over.theme();
        std::string         line;
        for (const auto& [part, colour] : {std::pair{"ground", "surface_variant"}, {"space", "background"}, {"title", "background"}, {"title_focused", "surface"}, {"ink", "text_muted"}, {"ink_focused", "text"}, {"edge", "border"}, {"close", "text_muted"}})
            line += std::format(R"({}"{}":"{}")", line.empty() ? "" : ",", part, hex(theme.color(colour)));
        desk->ask(std::format(R"({{"op":"interface.style","colours":{{{}}}}})", line));
    }
};

void know_components() {
    static const bool known = (omui::register_base_components(), omui::register_catalog_palette(), true);
    (void)known;
}

Interface::Interface(omui::Runtime& ground, omui::Runtime& over, Options options) : state_{std::make_unique<State>(ground, over, std::move(options))} {
    know_components();
    auto& state = *state_;
    if (!state.options.clock) state.options.clock = [] { return static_cast<std::int64_t>(std::time(nullptr)); };
    if (!state.options.local)
        state.options.local = [](std::int64_t at) {
            const auto        moment = static_cast<std::time_t>(at);
            const auto* const here = std::localtime(&moment);
            return here ? (at / 86400) * 86400 + here->tm_hour * 3600 + here->tm_min * 60 + here->tm_sec : at;
        };
    workbench::show_acts();
    state.dress();
    state.give_verbs(ground), state.give_verbs(over);
    for (const auto name : kLists) state.put(name, {});
    state.find_plugins();
    state.tells_time();
    ground.mount("main", state.lower());
    over.mount("main", state.upper());
    omui::show_agent_presence(over);                                       // who is at work, over everything
}
Interface::~Interface() {
    for (auto* const runtime : {&state_->ground, &state_->over}) runtime->unmount("main");
}

void Interface::meets(Desk& desk) {
    state_->desk = &desk;
    desk.ask(std::format(R"({{"op":"interface.room","kept":[{},0,0,0]}})", state_->options.bar));
    state_->colours();
}
void Interface::told(Facts facts) { state_->told(std::move(facts)); }
const std::vector<std::string>& Interface::troubles() const { return state_->troubles; }
workbench::PluginHost& Interface::plugins() { return state_->plugins; }

}  // namespace odesk::shell
