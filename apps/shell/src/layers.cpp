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
import workbench.view;

namespace odesk::shell {

namespace {

using omui::Element;
using omui::Row;
using omui::Value;

constexpr std::array<std::string_view, 2> kTheme{"neutral", "compact"};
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
    omui::Runtime&         ground;
    omui::Runtime&         over;
    Options                options;
    workbench::PluginHost  plugins;
    std::unique_ptr<workbench::PluginDesign> design;
    std::unique_ptr<omui::app::Places>       beneath, above;    // what stands in each layer
    std::unique_ptr<PointerView>             pointer_view;
    Desk*                  desk { nullptr };
    Facts                  facts;
    Ways                   ways;
    bool                   drew { false };            // some window is drawn where the facts do not have it
    std::vector<std::string> troubles;
    std::size_t            noticed { 0 };
    std::vector<Row>       notices;                   // what went wrong, for as long as it takes to read

    // An empty desktop, until it has said what is there.
    omui::Signal<Value>       state = omui::signal<Value>(omui::parse_json(R"({"version":0,"view":"workspace","screen":[0,0],"current":1,"front":{"window":0,"title":"","program":""}})").value_or(Value{}));
    omui::Signal<Value>       time = omui::signal<Value>(Value{}.set("hours", 0).set("minutes", 0).set("text", std::string{}));
    omui::Signal<Value>       open = omui::signal<Value>(Value(std::string{}));
    omui::Signal<Value>       room = omui::signal<Value>(Value{}.set("start", 0).set("end", 0));
    omui::Signal<Value>       pointer = omui::signal<Value>(Value{}.set("name", std::string("default")).set("pressed", false).set("sought", false).set("x", 0).set("y", 0));
    omui::Signal<Value>       then = omui::signal<Value>(moment_of(0, 0));
    std::vector<Value>        done;                   // `desktop.log`, the latest last
    std::uint64_t             read { 0 };             // its last number
    std::vector<Value>        moments;                // `desktop.past`, while the view that shows it is open
    std::vector<Value>        startable;              // `desktop.programs`, as they were when `find` was opened
    std::size_t               looked { 0 };           // which of them
    bool                      plays { false };
    omui::Signal<std::uint64_t> moved = omui::signal<std::uint64_t>(0);     // another when windows set out

    State(omui::Runtime& ground, omui::Runtime& over, Options given)
        : ground{ground}, over{over}, options{std::move(given)}, plugins{workbench::HostOptions{.product = "odesk", .gives = {"desk@1"}, .project = options.own.parent_path(), .programs = false}} {}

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
                if (const auto kept = model.push(rows); !kept) {
                    troubles.push_back(std::format("`{}`: {}", name, kept.error().text()));
                    std::println(std::cerr, "odesk-shell: {}", troubles.back());    // said when it happens: an empty list alone tells nobody
                }
            });
        }
    }

    // ── what is asked ──

    // `answered`: what cannot be taken back was asked about here, and they said yes (openas §3.2).
    void asks(std::string_view operation, Value args, bool answered = false) {
        if (!desk) return;
        if (answered) args.set("answer", std::string("yes"));
        const std::string given = args.map() ? args.json() : std::string("{}");
        if (standing(std::string(open.peek().as_string()), "desk/find")) opens({});    // found, and done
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
        return above && above->stands(place, id);
    }
    void opens(std::string view) {
        if (view.empty() && open.peek().as_string().empty()) return;
        if (open.peek().as_string() == view) view.clear();
        open.set(Value(view));
        plays = false, moments.clear(), looked = 0;
        if (looks_back()) reads_past();
        if (desk && standing(std::string(view), "desk/find"))
            desk->ask(R"({"op":"desktop.programs"})", [this](const Answer& answer) {
                const auto* const all = answer.data.get("programs");
                startable = all && all->list() ? *all->list() : std::vector<Value>{};
                finds();
            });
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

    // What `find` finds, in this order where nothing is typed: the windows by their names, what a person does with the one in
    // front, the workspaces, what the desktop shows and does as a whole. What only an agent asks for is an agent's to find; and
    // each of these is asked as the person's own, so it is run by their hand alone.
    void finds() {
        auto& set = omui::palette::command_set("desktop");
        while (!set.commands().empty()) set.remove(std::string(set.commands().front().source));
        const auto offers = [&](std::string id, std::string title, std::string keywords, std::function<void()> does) {
            set.add({.id = std::move(id), .source = "desktop", .operation = {}, .title = std::move(title), .keywords = std::move(keywords), .params = {}, .effect = omui::Effect::reversible, .person = true},
                    [does = std::move(does)](const omui::palette::Call&) -> omui::palette::Outcome { return does(), omui::palette::Outcome{}; });
        };
        const auto words = [](std::string_view key, const Value& of = Value{}.set("window", std::string{})) { return omui::translate(std::format("find.{}", key), of); };
        if (const auto* const all = facts.all.get("windows"); all && all->list())
            for (const auto& each : *all->list()) {
                const auto number = static_cast<std::int64_t>(number_of(each, "window"));
                offers(std::format("window.{}", number), text_of(each, "title"), text_of(each, "program"), [this, number] { asks("desktop.focus", Value{}.set("window", number)); });
            }
        for (const auto& each : startable) {
            const auto name = text_of(each, "name");
            offers("start." + name, words("start", Value{}.set("program", text_of(each, "title"))), std::format("start open run {} {}", name, text_of(each, "summary")), [this, name] { asks("desktop.start", Value{}.set("name", name)); });
        }
        const auto* const front = facts.all.get("front");
        const auto        window = front ? static_cast<std::int64_t>(number_of(*front, "window")) : 0;
        const auto        named = Value{}.set("window", front ? text_of(*front, "title") : std::string{});
        if (window) {
            offers("whole", words("whole", named), "fullscreen maximize", [this, window] { asks("desktop.stand", Value{}.set("window", window).set("as", std::string("fullscreen"))); });
            offers("away", words("away", named), "minimize hide", [this, window] { asks("desktop.stand", Value{}.set("window", window).set("as", std::string("put_away"))); });
            offers("close", words("close", named), "quit", [this, window] { asks("desktop.close", Value{}.set("window", window), true); });
        }
        if (const auto* const all = facts.all.get("workspaces"); all && all->list())
            for (const auto& each : *all->list()) {
                const auto number = static_cast<std::int64_t>(number_of(each, "workspace"));
                if (const auto* const current = each.get("current"); current && current->as_bool()) continue;
                const auto name = text_of(each, "name");
                offers(std::format("workspace.{}", number), name.empty() ? words("workspace", Value{}.set("number", number)) : name, "workspace desktop", [this, number] { asks("desktop.show", Value{}.set("workspace", number)); });
            }
        const auto is = [this](std::string_view name) { const auto* const one = facts.all.get(name); return one && one->as_bool(); };
        const bool dark = is("dark"), stopped = is("stopped");
        offers("everything", words("everything"), "overview plane", [this] { asks("desktop.overview", Value{}); });
        offers("dark", words(dark ? "light" : "dark"), "appearance theme light dark", [this, dark] { asks("desktop.appearance", Value{}.set("dark", !dark)); });
        offers("watch", words("watch"), "agents watch log", [this] { opens("watch"); });
        offers("replay", words("replay"), "past history replay", [this] { opens("replay"); });
        offers("stop", words(stopped ? "go_on" : "stop"), "agents stop", [this, stopped] { asks(stopped ? "desktop.go_on" : "desktop.stop", Value{}); });
        // Something said to whoever works here, at the window in front; they find it among the desktop's remarks.
        set.add({.id = "remark", .source = "desktop", .operation = {}, .title = window ? words("remark", named) : words("remark.desktop"), .keywords = "agent remark note tell say", .params = {{.name = "text", .type = "string", .doc = words("remark.text"), .values = {}}}, .effect = omui::Effect::reversible, .person = true},
                [this, window](const omui::palette::Call& call) -> omui::palette::Outcome { return remarks(window, text_of(call.args, "text")), omui::palette::Outcome{}; });
    }

    // ── the plugins and where they stand ──

    void find_plugins() {
        std::error_code failed;
        if (!options.own.empty()) std::filesystem::create_directories(options.own, failed);
        for (const auto& directory : options.own.empty() ? options.plugins : std::vector{options.own})
            for (const auto& problem : plugins.discover(directory)) trouble(problem.text());
        std::vector<std::string> names;
        for (const auto* const each : plugins.plugins()) names.push_back(each->manifest.name);
        for (const auto& name : names) {
            if (const auto enabled = plugins.enable(name); !enabled) trouble(enabled.error());
            else if (const auto active = plugins.activate(name); !active) trouble(active.error());
        }
        const auto places_of = [this](omui::Runtime& runtime, std::vector<std::string> which) {
            return std::make_unique<omui::app::Places>(runtime, plugins, omui::app::PlacesOptions{
                .which = std::move(which),
                .gives = [this](std::string_view name) -> std::optional<omui::Signal<Value>> {
                    if (name == "state") return state;
                    if (name == "time") return time;
                    if (name == "open") return open;
                    if (name == "room") return room;
                    if (name == "then") return then;
                    if (name == "pointer") return pointer;
                    return std::nullopt;
                },
                .models = {kLists.begin(), kLists.end()},
                .trouble = [this](std::string what) { trouble(std::move(what)); },
                .keeps = &runtime == &over});
        };
        beneath = places_of(ground, {"desk/ground"}), above = places_of(over, {"desk/bar", "desk/find", "desk/views", "desk/notices", "desk/pointer_effects"});
        pointer_view = std::make_unique<PointerView>(over, plugins, [this](std::string what) { trouble(std::move(what)); });
        pointer_view->on_another([this] {
            if (!worn.empty()) dresses_agents();
        });
        plugins.on_apps([this] { follows_pointer(); });
        if (options.own.empty()) return;
        const auto shows = [this](const workbench::PluginEntry& plugin) { return beneath->shows(plugin.manifest, plugin.directory).and_then([&] { return above->shows(plugin.manifest, plugin.directory); }).and_then([&] { return pointer_view->shows(plugin.manifest, plugin.directory); }); };
        design = std::make_unique<workbench::PluginDesign>(plugins, options.own, workbench::DesignOptions{.history = {}, .shows = shows, .commits = true,
            // A version of the desktop is its interface and how it stands.
            .beside = workbench::Beside{.path = std::string(kStands),
                                        .read = [this]() -> std::optional<std::string> { return facts.version ? std::optional(stands_of(facts.all)) : std::nullopt; },
                                        .put = [this](std::string_view stands) -> std::expected<void, std::string> {
                                            const auto asked = requests_for(stands, facts.all);
                                            if (!asked) return std::unexpected(asked.error());
                                            if (desk) for (const auto& line : *asked) desk->ask(line);
                                            return {};
                                        }}});
        if (!options.plugins.empty())
            if (const auto follows = design->follows(options.plugins.front()); !follows) trouble(follows.error());
        beneath->stand(), above->stand();
        for (auto* const runtime : {&ground, &over}) runtime->add_subject(*design);    // a program is read by the first of its windows (opensal §13)
    }
    // ── the person's pointer ──

    // Asked for where a plugin draws it, and where it is only where one draws what goes with it.
    void follows_pointer() {
        if (!desk) return;
        const auto draws = [&](std::string_view place) { return std::ranges::any_of(plugins.apps(), [&](const auto& one) { return one.runs && std::ranges::contains(omui::app::views_of(*one.app), place, &omui::app::Placed::place); }); };
        const bool goes_with = draws("desk/pointer_effects");
        if (goes_with || draws("desk/pointer")) desk->follow_pointer(goes_with);
    }
    void told(const PointerNow& now) {
        pointer_view->told(now);
        pointer.set(Value{}.set("name", now.name).set("pressed", now.pressed).set("sought", now.sought).set("x", now.x).set("y", now.y));
    }
    // A window has all of the interface's screen: the bar is out of its way, until a person opens a view.
    [[nodiscard]] bool filled() const {
        const Value       all = state.get();
        const auto* const windows = all.get("windows");
        const auto* const screens = all.get("screens");
        const auto        ours = [&](const Value& window) { return !screens || !screens->list() || screens->list()->empty() || number_of(window, "screen") == number_of(screens->list()->front(), "screen"); };
        const auto        fills = [&](const Value& window) {
            const auto* const shown = window.get("shown");
            return shown && shown->as_bool() && text_of(window, "as") == "fullscreen" && ours(window);
        };
        return open.get().as_string().empty() && text_of(all, "view") == "workspace" && windows && windows->list() && std::ranges::any_of(*windows->list(), fills);
    }
    // Where a view draws nothing, what lies beneath is pressed.
    static std::vector<Element> all_at(omui::app::Places& places, std::string_view place, std::string_view id = {}) {
        auto all = places.at(place, id);
        for (auto& each : all) each.prop("pointer_events", omui::Prop<std::string>(std::string("children")));
        return all;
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
                const auto part = part_of(one, ctx.size);
                if (!part) return;
                const auto at = *part;
                ctx.list.stroke_round_rect({at.x + 1.5f, at.y + 1.5f, at.width - 3, at.height - 3}, omui::CornerRadii::all(6), 3, mrender::Paint::solid(omui::agent_ink(ctx.theme, static_cast<std::size_t>(participant_of(text_of(one, "who"))))));
            });
            if (ways.moving(ctx.services.now().count())) ctx.services.invalidate_paint(ctx.node);
        }});
    }
    // The keys the desktop leaves to its interface: Super and the space bar, which has it typed to, open what finds, or shut it;
    // Escape shuts whatever is open, where nothing in it has a use of its own for the key.
    void takes_keys() {
        auto& does = omui::palette::command_set("keys");
        does.add({.id = "find", .source = "interface", .operation = "interface.open", .title = "find", .keywords = {}, .params = {}, .effect = omui::Effect::reversible},
                 [this](const omui::palette::Call&) -> omui::palette::Outcome { return opens("find"), omui::palette::Outcome{}; });
        does.add({.id = "close", .source = "interface", .operation = "interface.close", .title = "close", .keywords = {}, .params = {}, .effect = omui::Effect::reversible},
                 [this](const omui::palette::Call&) -> omui::palette::Outcome { return opens({}), omui::palette::Outcome{}; });
        if (auto& keys = omui::palette::keymap("desktop"); keys.bindings().empty()) (void)keys.add("Super+Space", "find"), (void)keys.add("Escape", "close");
    }
    Element upper() {
        return omui::command_keys({.id = "over.keys", .keymap = "desktop", .set = "keys", .width = kWhole, .height = kWhole}, {layers()});
    }
    Element layers() {
        return omui::stack({.id = "over", .width = kWhole, .height = kWhole},
                           {ways_frames(), outlines(),
                            omui::column({.id = "over.page", .width = kWhole, .height = kWhole},
                                         {omui::column({.id = "bar", .width = kWhole, .height = static_cast<float>(options.bar), .shrink = 0.0f}, {omui::dynamic([this] { return filled() ? std::vector<Element>{} : all_at(*above, "desk/bar"); })}),
                                          omui::stack({.id = "views", .width = kWhole, .min_height = 0.0f, .grow = 1.0f},
                                                      {omui::dynamic([this] {
                                                           const auto which = std::string(open.get().as_string());
                                                           if (which.empty()) return std::vector<Element>{};
                                                           auto out = all_at(*above, "desk/find", which);
                                                           out.append_range(all_at(*above, "desk/views", which));
                                                           return out;
                                                       }),
                                                       omui::dynamic([this] { return all_at(*above, "desk/notices"); })})}),
                            // What goes with the pointer, over everything and in nobody's way.
                            omui::stack({.id = "pointer.effects", .width = kWhole, .height = kWhole}, {omui::dynamic([this] { return above->at("desk/pointer_effects"); })}).prop("pointer_events", omui::Prop<std::string>(std::string("none")))});
    }
    Element lower() {
        return omui::stack({.id = "ground", .width = kWhole, .height = kWhole}, {omui::dynamic([this] { return all_at(*beneath, "desk/ground"); })});
    }

    // ── what is so ──

    void told(Facts now) {
        ways.less_motion(over.reduce_motion());                    // as the person wants it: where a window went is told on a slow machine too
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
            shows_agents(), shows_notices(), shows_pointers();
        });
        if (const auto log = static_cast<std::uint64_t>(number_of(facts.all, "log")); log != asked_log) asked_log = log, reads_log();
        if (looks_back()) reads_past();
        std::vector<double> scales;
        if (const auto* const screens = facts.all.get("screens"); screens && screens->list())
            for (const auto& each : *screens->list()) scales.push_back(std::max(0.5, number_of(each, "density")));
        pointer_view->upon(scales.empty() ? std::vector{1.0} : std::move(scales));
        if (!std::ranges::equal(agents_here(), worn | std::views::keys)) dresses_agents();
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
            agents.push_back({std::format("agent-{}", agents.size()), Value{}.set("name", name).set("actor", actor).set("position", text_of(each, "position")).set("number", static_cast<std::int64_t>(agents.size())).set("windows", of)
                                         .set("last", did ? text_of(*last, "words") : std::string{}).set("done", !did || text_of(*last, "outcome") == "needs-answer" || (last->get("done") && last->get("done")->as_bool())).set("when", did ? text_of(*last, "when") : std::string{})});
        }
        put("agents", agents);
    }

    // The pointers agents have of their own, each where it is in its window: it goes along with that. Drawn as every participant
    // is (omui's agent presence), by who it is and in their colour. One upon another screen the desktop draws itself.
    void shows_pointers() {
        auto* const presence = over.kernel_books().presence.get();
        const auto* const all = facts.all.get("participants");
        if (!presence) return;
        const double now = over.now().count();
        std::vector<std::string> here;
        for (const auto& each : all && all->list() ? *all->list() : std::vector<Value>{}) {
            const auto who = text_of(each, "who");
            const auto place = place_in(each);
            if (!place) continue;
            presence->point(who, meng::agent::Pointed{.target = {"desktop", std::format("window/{}", static_cast<std::uint64_t>(number_of(each, "window")))}, .place = *place, .time = {}, .doing = text_of(each, "does")}, now);
            here.push_back(who);
        }
        for (const auto& who : std::exchange(pointing, here))
            if (!std::ranges::contains(here, who)) presence->point(who, std::nullopt, now);
    }
    std::vector<std::string> pointing;                                     // those who had one
    // Each agent's pointer is the design's too, in its colour: a picture the theme names among its marks. With none, or one that
    // cannot be seen so, it is omui's own.
    std::map<std::string, std::optional<mrender::ImageRef>, std::less<>> worn;
    std::set<std::string> agents_here() const {
        std::set<std::string> out;
        const auto* const     all = facts.all.get("places");
        for (const auto& each : all && all->list() ? *all->list() : std::vector<Value>{})
            if (auto actor = text_of(each, "actor"); actor.starts_with("agent:")) out.insert(std::move(actor));
        return out;
    }
    void dresses_agents() {
        const auto  before = std::exchange(worn, {});
        std::string marks;
        for (const auto& who : agents_here()) {
            auto&      picture = worn[who];
            const auto one = pointer_view->of(hex(omui::agent_ink(over.theme(), static_cast<std::size_t>(participant_of(who)))));
            if (!one) continue;
            picture = over.images().add(one->width, one->height, one->pixels);
            marks += std::format(R"({}{}:{{"figure":{{"picture":"image:{}","box":[{},{}],"hot":[{},{}]}}}})", marks.empty() ? "" : ",", mlibs::quote::json("pointer:" + who), picture->id,
                                 one->width / one->scale, one->height / one->scale, one->hot_x / one->scale, one->hot_y / one->scale);
        }
        auto layers = kTheme | std::ranges::to<std::vector<std::string>>();
        if (const auto read = omui::theme::library().add(std::format(R"({{"$format":"theme@1","theme":{{"pointers":{{"overlay":true,"marks":{{{}}}}}}}}})", marks), "pointers"); read) layers.emplace_back("pointers");
        else trouble(read.error().front().text());
        if (const auto put = omui::theme::apply(over, layers); !put) trouble(put.error().text());
        for (const auto& [who, picture] : before)
            if (picture) over.images().remove(*picture);
    }
    // Where in its window a participant's pointer is, where it is upon this screen.
    std::optional<meng::agent::Place> place_in(const Value& participant) const {
        const auto* const at = participant.get("at");
        const auto        window = std::ranges::find(facts.windows, static_cast<std::uint64_t>(number_of(participant, "window")), &Facts::Window::id);
        if (!at || !at->list() || at->list()->size() != 2 || window == facts.windows.end()) return std::nullopt;
        const auto x = (*at->list())[0].as_double(), y = (*at->list())[1].as_double();
        if (x < 0 || y < 0 || x >= over.size().width || y >= over.size().height) return std::nullopt;
        return meng::agent::Place{.at = {x - window->at.x, y - window->at.y}, .count = 2};
    }

    // An agent's act as it is done: its pointer goes to the window it is about, and the window answers (workbench.view).
    bool first_read { false };
    void seen_done(const Value& what) {
        using meng::agent::ActKind;
        auto* const acts = over.kernel_books().acts.get();
        auto* const presence = over.kernel_books().presence.get();
        // An answer ends the asking of the one it is given to.
        const bool  answered = text_of(what, "operation") == "approve";
        const auto  actor = text_of(what, answered ? "of" : "actor");
        if (!acts || !presence || !actor.starts_with("agent:")) return;
        constexpr std::array<std::pair<std::string_view, ActKind>, 10> kinds{{{"desktop.focus", ActKind::select}, {"desktop.show", ActKind::select}, {"desktop.move", ActKind::move}, {"desktop.place", ActKind::move}, {"desktop.stand", ActKind::set},
                                                                             {"desktop.workspace", ActKind::set}, {"desktop.close", ActKind::remove}, {"desktop.dismiss", ActKind::remove}, {"desktop.input", ActKind::run}, {"desktop.pointed", ActKind::look}}};
        const auto operation = text_of(what, "operation");
        const auto kind = std::ranges::find(kinds, operation, &std::pair<std::string_view, ActKind>::first);
        const bool well = answered ? text_of(what, "answer") == "yes" : what.get("done") && what.get("done")->as_bool();
        const auto window = static_cast<std::int64_t>(number_of(what, "window"));
        const double now = over.now().count();
        presence->come(actor, now);
        meng::agent::Act act{.actor = actor, .kind = text_of(what, "outcome") == "needs-answer" ? ActKind::ask : !well ? ActKind::refuse : kind == kinds.end() ? ActKind::look : kind->second, .operation = operation, .targets = {}, .intent = text_of(what, "words"), .text = text_of(what, "words"), .at = now};
        if (operation == "desktop.look_at" && well) act.targets.push_back({"desktop", std::format("look_at/{}", actor)});
        else if (window > 0) act.targets.push_back({"desktop", std::format("window/{}", window)});
        // What its own hand did is seen where that hand is.
        if (const auto* const all = facts.all.get("participants"); operation == "desktop.input" && all && all->list())
            for (const auto& each : *all->list())
                if (text_of(each, "who") == actor && static_cast<std::int64_t>(number_of(each, "window")) == window) act.place = place_in(each).value_or(meng::agent::Place{});
        act.number = acts->begin(act), act.ended = now;
        acts->end(act);
    }
    // What a request to look is about, as it is drawn now: a part of a window or the whole of it, or the screen.
    std::optional<omui::Rect> part_of(const Value& look_at, omui::Size screen) const {
        const auto window = static_cast<std::uint64_t>(number_of(look_at, "window"));
        const auto place = window ? drawn_at(window) : std::optional{omui::Rect{0, 0, screen.width, screen.height}};
        const auto* const part = look_at.get("at");
        if (!place || !part || !part->list() || part->list()->size() != 4) return place;
        const auto four = [&](std::size_t n) { return static_cast<float>((*part->list())[n].as_double()); };
        return omui::Rect{place->x + four(0), place->y + four(1), four(2), four(3)};
    }
    // Where a window is drawn now, or what one asks the person to look at, for who marks something at it.
    std::optional<omui::Rect> drawn(const omui::Showing& what) const {
        if (what.target.subject != "desktop") return std::nullopt;
        if (what.target.at.starts_with("look_at/")) {
            std::optional<omui::Rect> last;
            each_look_at([&](const Value& one) {
                if (text_of(one, "who") == std::string_view(what.target.at).substr(8)) last = part_of(one, over.size());
            });
            return last;
        }
        if (!what.target.at.starts_with("window/")) return std::nullopt;
        std::uint64_t id = 0;
        const auto    digits = std::string_view(what.target.at).substr(7);
        std::from_chars(digits.data(), digits.data() + digits.size(), id);
        const auto at = drawn_at(id);
        if (!at || !what.place || what.place->count != 2) return at;
        return omui::Rect{at->x + static_cast<float>(what.place->at[0]), at->y + static_cast<float>(what.place->at[1]), 0, 0};
    }
    std::optional<omui::Rect> drawn_at(std::uint64_t id) const {
        // What lies upon another screen is not here: these layers are the first one's.
        const auto rect_of = [size = over.size()](const Rect& r) -> std::optional<omui::Rect> {
            if (r.x + r.width <= 0 || r.y + r.height <= 0 || r.x >= size.width || r.y >= size.height) return std::nullopt;
            return omui::Rect{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.width), static_cast<float>(r.height)};
        };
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
                // A reading asked while another was under way brings the same ones again: each is taken once.
                if (!done.empty() && number_of(each, "number") <= number_of(done.back(), "number")) continue;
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
    [[nodiscard]] bool looks_back() const { return standing(std::string(open.peek().as_string()), "desk/views") && open.peek().as_string() == std::string_view{"replay"}; }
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
        const auto layers = kTheme | std::ranges::to<std::vector<std::string>>();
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
        pointer_view->again();                                             // its colours are of the theme's too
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
    state.takes_keys();
    state.tells_time();
    ground.mount("main", state.lower());
    over.mount("main", state.upper());
    omui::show_agent_presence(over);                                       // who is at work, over everything
}
Interface::~Interface() {
    if (state_->design)
        for (auto* const runtime : {&state_->ground, &state_->over}) runtime->remove_subject(*state_->design);
    for (auto* const runtime : {&state_->ground, &state_->over}) runtime->unmount("main");
    // The sets are the program's; what is asked of this interface goes with it.
    for (const auto source : {"desktop", "windows", "remarks"}) omui::palette::command_set("desktop").remove(source);
    omui::palette::command_set("keys").remove("interface");
}

void Interface::meets(Desk& desk) {
    state_->desk = &desk;
    desk.ask(std::format(R"({{"op":"interface.room","kept":[{},0,0,0]}})", state_->options.bar));
    state_->pointer_view->meets(desk);
    state_->follows_pointer();
    state_->colours();
}
void Interface::told(Facts facts) { state_->told(std::move(facts)); }
void Interface::told(const PointerNow& pointer) { state_->told(pointer); }
const std::vector<std::string>& Interface::troubles() const { return state_->troubles; }
workbench::PluginHost& Interface::plugins() { return state_->plugins; }
workbench::PluginDesign* Interface::design() { return state_->design.get(); }

}  // namespace odesk::shell
