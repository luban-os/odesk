// odesk.shell: the interface over a desktop that is a stand-in — it is told facts and asked nothing it does not answer —,
// drawn without a screen: what a person sees is the facts, what they press is an operation, and what is under way moves.
import std;
import mcpplibs.mtest;
import meng.agent;
import mlibs.i18n;
import mlibs.i18n.cldr;
import omui.core;
import omui.host.headless;
import omui.ui.palette;
import omui.view;
import openas;
import odesk.shell;
import workbench;
import workbench.cts;

using namespace mcpplibs::mtest;
using namespace odesk::shell;
using omui::Value;

namespace {

// This package's plugins, from its own directory or from the workspace's.
std::filesystem::path plugins() { return std::filesystem::is_directory("plugins") ? "plugins" : "apps/shell/plugins"; }

// A desktop that keeps what it was asked, and answers as told.
struct StandIn final : Desk {
    std::vector<std::string>                            asked;
    std::map<std::string, std::string, std::less<>>     answers;    // by what a request begins with
    std::vector<std::pair<std::uint64_t, std::vector<Drawn>>> presented;
    void ask(std::string line, std::function<void(const Answer&)> then) override {
        asked.push_back(line);
        if (!then) return;
        for (const auto& [begins, data] : answers)
            if (line.contains(begins)) return then({.done = true, .data = omui::parse_json(data).value_or(Value{}), .error = {}});
        then({.done = true, .data = {}, .error = {}});
    }
    void present(std::uint64_t version, std::vector<Drawn> windows) override { presented.emplace_back(version, std::move(windows)); }
    std::size_t times(std::string_view of) const { return static_cast<std::size_t>(std::ranges::count_if(asked, [&](const auto& line) { return line.contains(of); })); }
};

std::string window(int number, std::string_view title, std::string_view at, bool focused = false, bool held = false) {
    return std::format(R"({{"window":{},"title":"{}","program":"notes","run":1,"workspace":1,"at":{},"as":"placed","shown":true,"focused":{},"held":{}}})", number, title, at, focused, held);
}
// As `desktop.state` answers it.
Facts facts(std::uint64_t version, std::string_view windows, std::uint64_t log = 0, std::string_view view = "workspace", std::string_view screen = "[800,600]") {
    auto value = omui::parse_json(std::format(R"({{"version":{},"view":"{}","screen":{},"camera":[0,0,1],"current":1,"front":{{"window":1,"title":"A letter","program":"notes"}},"trusted":[0,0,120,36],"stopped":false,
        "waiting":0,"log":{},"workspaces":[{{"workspace":1,"name":"","rule":"tile","windows":1,"at":[0,0,800,600],"current":true}},{{"workspace":2,"name":"Letters","rule":"tile","windows":0,"at":[0,0,800,600],"current":false}}],
        "windows":[{}],"programs":[{{"run":1,"name":"notes","actor":"","confined":""}}],"places":[{{"name":"person","path":"","actor":"","position":"owner"}},{{"name":"ada","path":"","actor":"agent:ada","position":""}}]}})", version, view, screen, log, windows));
    expect(fatal(value.has_value()));
    auto out = facts_of(*std::move(value));
    expect(fatal(out.has_value()));
    return *std::move(out);
}

struct Table {
    std::int64_t   clock { 36000 };                   // ten o'clock
    omui::Headless ground, over;
    StandIn        desk;
    Interface      interface;

    explicit Table(std::vector<std::filesystem::path> given = {plugins()}, std::filesystem::path own = {}, omui::Size size = {800, 600})
        : ground{{.size = size, .background = omui::Color::transparent()}}, over{{.size = size, .background = omui::Color::transparent()}},
          interface{ground.runtime(), over.runtime(), {.plugins = std::move(given), .own = std::move(own), .clock = [this] { return clock; }, .local = [](std::int64_t at) { return at; }}} {
        interface.meets(desk);
        interface.told(facts(1, window(1, "A letter", std::format("[0,36,{},{}]", size.width, size.height - 36), true), 0, "workspace", std::format("[{},{}]", size.width, size.height)));
        over.settle(omui::seconds(1));
    }
    // A person's verb, as a view's press asks it.
    bool does(std::string_view verb, Value args = {}) {
        const bool done = over.runtime().verbs().invoke(verb, {.args = std::move(args)}).exit_code().value_or(1) == 0;
        over.settle(omui::seconds(1));
        return done;
    }
    bool shows(std::string_view text) {
        return std::ranges::any_of(over.tree().snapshot().nodes, [&](const auto& node) { return node.name.contains(text) || node.value.as_string().contains(text); });
    }
};

}  // namespace

UTest Shell__TheBarIsTheFacts{"Shell.TheBarIsTheFacts", tag{"shell"}, [] {
    Table table;
    expect(table.interface.troubles().empty()) << (table.interface.troubles().empty() ? "" : table.interface.troubles().front());
    expect(table.desk.times(R"("op":"interface.room")") == 1 && table.desk.times(R"("op":"interface.style")") == 1);
    expect(table.over.text("bar.time") == "10:00") << table.over.text("bar.time");
    expect(table.over.text("bar.front.title") == "A letter");
    const auto strip = table.over.bounds("bar.strip");
    expect(strip.x == 0 && strip.width == 800 && strip.height == 36) << strip.width;
    expect(table.over.bounds("bar.overview").x >= 120) << "it leaves what the desktop keeps for itself";
    // Where nothing is drawn, what lies beneath is seen.
    const auto& pixels = table.over.pixels();
    expect(pixels.at(400, 300).a == 0 && pixels.at(400, 2).a == 255);
    // A press is the operation an agent would ask.
    table.over.click("bar.overview");
    expect(table.desk.times(R"("op":"desktop.overview")") == 1);
}};

UTest Shell__OnATelephoneNothingLiesOverAnother{"Shell.OnATelephoneNothingLiesOverAnother", tag{"shell"}, [] {
    Table      table({plugins()}, {}, {411, 914});
    const auto kept = 120.0f, front = table.over.bounds("bar.front").x, end = table.over.bounds("bar.front").right();
    expect(front >= kept) << "what the desktop keeps for itself is clear: " << front;
    expect(table.over.bounds("bar.agents").x >= end && table.over.bounds("bar.time").x >= table.over.bounds("bar.agents").right() && table.over.bounds("bar.time").right() <= 411)
        << "the middle gives way to who works here and the time";
    expect(table.over.bounds("bar.front").width >= 60);
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta});
    table.over.settle(omui::seconds(1));
    const auto find = table.over.bounds("find.field");
    expect(find.x >= 0 && find.right() <= 411 && find.width > 380) << std::format("what finds: {} … {}", find.x, find.right());
}};

UTest Shell__AKeyOpensWhatFinds{"Shell.AKeyOpensWhatFinds", tag{"shell"}, [] {
    Table table;
    // The desktop has the interface typed to at Super and the space bar, and leaves it the key.
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta});
    table.over.settle(omui::seconds(1));
    expect(table.over.bounds("find.field").width > 0) << "it is open";
    expect(table.desk.times(R"({"op":"interface.type","on":true})") == 1) << "and typed to";
    // What is typed goes in it at once, and Enter does what is found first.
    table.over.type("a letter");
    table.over.settle(omui::seconds(1));
    table.over.key(omui::Key::enter);
    table.over.settle(omui::seconds(1));
    expect(table.desk.times(R"("op":"desktop.focus")") == 1) << "the window of that name: " << table.desk.asked.back();
    expect(table.desk.times(R"({"op":"interface.type","on":false})") == 1) << "and it is shut";
    // Again, and away with it by the same key, or by Escape.
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta}), table.over.settle(omui::seconds(1));
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta}), table.over.settle(omui::seconds(1));
    expect(table.desk.times(R"({"op":"interface.type","on":false})") == 2);
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta}), table.over.settle(omui::seconds(1));
    table.over.key(omui::Key::escape), table.over.settle(omui::seconds(1));
    expect(table.desk.times(R"({"op":"interface.type","on":false})") == 3);
}};

UTest Shell__WhatFindsStartsPrograms{"Shell.WhatFindsStartsPrograms", tag{"shell"}, [] {
    Table table;
    table.desk.answers[R"("op":"desktop.programs")"] = R"({"programs":[{"name":"tally","title":"Tally","summary":"Counts up to a goal","version":"0.1.0"}]})";
    table.over.key(omui::Key::space, omui::Modifiers{omui::Modifier::meta});
    table.over.settle(omui::seconds(1));
    table.over.type("tally");
    table.over.settle(omui::seconds(1));
    table.over.key(omui::Key::enter);
    table.over.settle(omui::seconds(1));
    expect(table.desk.times(R"({"op":"desktop.start","name":"tally"})") == 1) << table.desk.asked.back();
    expect(table.desk.times(R"("op":"interface.type","on":false)") == 1) << "found, and done";
}};

UTest Shell__HowItStandsIsAText{"Shell.HowItStandsIsAText", tag{"shell"}, [] {
    const auto two = facts(7, window(1, "A letter", "[0,36,400,300]") + "," + window(2, "Another", "[400,36,400,300]"));
    const auto stands = stands_of(two.all);
    expect(stands == stands_of(facts(8, window(5, "A letter", "[0,36,400,300]") + "," + window(6, "Another", "[400,36,400,300]")).all)) << "a window's number is this run's alone:\n" << stands;
    const auto same = requests_for(stands, two.all);
    expect(same && same->empty()) << "nothing is asked where it stands so";
    // One was put away, the other moved, a workspace called otherwise: each is asked back, by its number now.
    auto other = two.all;
    auto windows = *other.get("windows")->list();
    windows[0].set("as", std::string("put_away")), windows[1].set("workspace", 2);
    auto spaces = *other.get("workspaces")->list();
    spaces[1].set("name", std::string("Notes"));
    other.set("windows", Value(std::move(windows))).set("workspaces", Value(std::move(spaces))).set("dark", true);
    const auto back = requests_for(stands, other);
    expect(fatal(back.has_value()));
    expect(*back == std::vector<std::string>{R"({"op":"desktop.appearance","dark":false})", R"({"op":"desktop.workspace","workspace":2,"name":"Letters","rule":"tile"})", R"({"op":"desktop.stand","window":1,"as":"placed"})", R"({"op":"desktop.move","window":2,"workspace":1})"})
        << (*back | std::views::join_with('\n') | std::ranges::to<std::string>());
    expect(!requests_for("no JSON", two.all));
}};

UTest Shell__TheDesktopIsChangedAsItRuns{"Shell.TheDesktopIsChangedAsItRuns", tag{"shell"}, [] {
    const auto own = temp_dir() / "own-interface";
    std::error_code failed;
    std::filesystem::remove_all(own, failed);
    Table table{{plugins()}, own};
    expect(table.interface.troubles().empty()) << (table.interface.troubles().empty() ? "" : table.interface.troubles().front());
    expect(fatal(table.interface.design() != nullptr));
    table.over.settle(omui::seconds(1));
    expect(table.over.text("bar.time") == "10:00") << "it begins as it is shipped";
    meng::agent::SubjectSession ada{{table.interface.design()}, {.actor = {openas::Kind::agent, "ada", {}}, .changes = std::make_shared<meng::agent::Changes>()}};
    const auto asks = [&](std::string_view line) {
        const auto answered = meng::agent::answer_to(ada, line);
        table.over.settle(omui::seconds(1));
        return answered;
    };
    const auto all = [](const auto& answered) { return answered.records | std::views::join | std::ranges::to<std::string>(); };
    // The text a person reads in the bar is another at once, and what they had open stays open.
    table.does("interface.open", Value{}.set("view", std::string("watch")));
    const auto edited = asks(R"({"op":"plugin.edit","path":"bar/ui/bar.view.xdef.ts","find":"{ expr: \"time.text\" }","put":"{ expr: \"format('at {}', time.text)\" }"})");
    expect(edited.exit_code == 0 && table.over.text("bar.time") == "at 10:00") << table.over.text("bar.time") << all(edited);
    // What would not be shown is refused and says why; nothing is another.
    const auto refused = asks(R"({"op":"plugin.edit","path":"bar/ui/bar.view.xdef.ts","find":"time.text","put":"hour.text"})");
    expect(refused.exit_code != 0 && all(refused).contains("hour") && table.over.text("bar.time") == "at 10:00") << all(refused);
    expect(table.interface.troubles().empty()) << "and the person is not troubled with it";
    // A plugin nobody shipped stands where it says, and goes with its undo.
    const auto made = asks(R"({"op":"plugin.edit","files":{"corner/corner.app.xdef.ts":"import { defineApp } from \"omui/define\";\nexport default defineApp({ name: \"corner\", version: \"0.1.0\", places: { desk: { notices: [{ id: \"corner\", view: \"ui/corner.view.xdef.ts\" }] } }, effects: [\"read\"] });\n","corner/ui/corner.view.xdef.ts":"import { defineView } from \"openmui/define\";\nexport default defineView({ omui: \"0.1\", view: { name: \"corner\", signals: { state: { type: \"map\", provided: true } }, root: { type: \"text\", id: \"corner.words\", props: { text: { expr: \"state.front.title\" } } } } });\n"}})");
    expect(made.exit_code == 0 && table.over.text("corner.words") == "A letter") << all(made);
    expect(asks(R"({"op":"undo"})").exit_code == 0 && table.over.bounds("corner.words").width == 0) << "it is gone";
    // On a branch the bar and the workspaces are others; back on the first, the desktop is asked to stand as it did there.
    table.interface.told(facts(20, window(1, "A letter", "[0,36,400,300]", true)));
    expect(asks(R"({"op":"plugin.history.branch","name":"trial"})").exit_code == 0 && asks(R"({"op":"plugin.history.switch","to":"trial"})").exit_code == 0);
    expect(asks(R"({"op":"plugin.edit","path":"bar/ui/bar.view.xdef.ts","find":"at {}","put":"now {}"})").exit_code == 0 && table.over.text("bar.time") == "now 10:00") << table.over.text("bar.time");
    auto moved = facts(21, window(1, "A letter", "[0,36,400,300]", true));
    auto windows = *moved.all.get("windows")->list();
    windows[0].set("workspace", 2);
    moved.all.set("windows", Value(std::move(windows)));
    table.interface.told(std::move(moved));
    const auto main = asks(R"({"op":"plugin.history.switch","to":"main"})");
    expect(main.exit_code == 0 && table.over.text("bar.time") == "at 10:00" && table.desk.times(R"({"op":"desktop.move","window":1,"workspace":1})") == 1) << table.over.text("bar.time") << " " << all(main) << table.desk.asked.back();
    expect(asks(R"({"op":"plugin.history.revert","to":"shipped"})").exit_code == 0 && table.over.text("bar.time") == "10:00") << "and all is as it was shipped";
}};

UTest Shell__WindowsGoTheirWay{"Shell.WindowsGoTheirWay", tag{"shell"}, [] {
    Ways ways;
    ways.told(facts(1, window(1, "A", "[0,36,400,300]")), 0);
    expect(!ways.at(0).empty() && ways.at(0).front().opacity < 0.05) << "it comes";
    expect(ways.at(1).empty() && !ways.moving(1)) << "and is there";
    ways.told(facts(2, window(1, "A", "[400,36,400,300]")), 1);
    double last = 0;
    for (double at = 1; at < 1.6; at += 1.0 / 60) {
        const auto drawn = ways.at(at);
        const double now = drawn.empty() ? 400 : drawn.front().at.x;
        expect(now >= last - 1e-6 && now <= 400 + 1e-6) << now;
        last = now;
    }
    expect(last == 400 && ways.at(1.6).empty());
    // Turned round on its way it goes on from where it is, and what a hand holds goes with it.
    ways.told(facts(3, window(1, "A", "[0,36,400,300]")), 2);
    const auto midway = ways.at(2.1).front().at.x;
    ways.told(facts(4, window(1, "A", "[400,36,400,300]")), 2.1);
    expect(std::abs(ways.at(2.1).front().at.x - midway) < 1);
    ways.told(facts(5, window(1, "A", "[100,36,400,300]", false, true)), 2.2);
    expect(ways.at(2.2).empty());
    ways.less_motion(true);
    ways.told(facts(6, window(1, "A", "[300,36,400,300]")), 3);
    expect(ways.at(3).empty()) << "for one who wants none there is no motion";
}};

UTest Shell__WhoWorksHereAndWhatTheyDid{"Shell.WhoWorksHereAndWhatTheyDid", tag{"shell"}, [] {
    Table table;
    table.desk.answers["desktop.log"] = R"({"last":7,"log":[{"number":7,"actor":"agent:ada","name":"ada","words":"Bring the window “A letter” to the front","outcome":"done","done":true,"text":"","window":1,"at":35990}]})";
    table.interface.told(facts(2, window(1, "A letter", "[0,36,800,564]", true), 7));
    expect(table.desk.times("desktop.log") == 1);
    table.over.settle(omui::seconds(1));
    const auto agents = table.over.bounds("bar.agents");
    expect(table.over.click("bar.agents")) << std::format("{} {} {} {}", agents.x, agents.y, agents.width, agents.height);
    table.over.settle(omui::seconds(1));
    expect(table.desk.times(R"("op":"interface.type","on":true)") == 1) << "what is open is typed to";
    expect(table.shows("Bring the window “A letter” to the front") && table.shows("ada"));
    // What an agent does while a person looks is seen: its pointer comes to the window.
    table.desk.answers["desktop.log"] = R"({"last":8,"log":[{"number":8,"actor":"agent:ada","name":"ada","operation":"desktop.focus","words":"Bring the window “A letter” to the front","outcome":"done","done":true,"text":"","window":1,"at":36001}]})";
    table.interface.told(facts(3, window(1, "A letter", "[0,36,800,564]", true), 8));
    const auto before = std::vector(table.over.pixels().pixels().begin(), table.over.pixels().pixels().end());
    table.over.advance(omui::seconds(0.5));
    std::size_t other = 0;
    const auto  after = table.over.pixels().pixels();
    for (std::size_t n = 800 * 60; n < after.size(); ++n)
        if (n % 800 < 460) other += !(after[n] == before[n]);
    expect(other > 40) << other;
    expect(table.over.click("watch.close"));
    table.over.settle(omui::seconds(1));
    expect(!table.over.find("watch.panel").valid());
    expect(table.desk.times(R"("on":false)") == 1) << table.desk.asked.back();
}};

// The pointer an agent has of its own is seen where it is, goes along with its window, and is gone when it is let go.
UTest Shell__AnAgentsPointerIsWhereItWorks{"Shell.AnAgentsPointerIsWhereItWorks", tag{"shell"}, [] {
    Table      table;
    const auto points = [&](std::uint64_t version, std::string_view at, std::string_view participants, std::uint64_t log = 0) {
        auto now = facts(version, window(1, "A letter", at, true), log);
        now.all.set("participants", omui::parse_json(participants).value_or(Value{}));
        table.interface.told(std::move(now));
        table.over.settle(omui::seconds(0.3));
    };
    // What is drawn within some pixels of a place.
    const auto drawn = [&](std::uint32_t x, std::uint32_t y) {
        const auto& pixels = table.over.pixels();
        int         some = 0;
        for (auto row = y - 12; row < y + 12; ++row)
            for (auto column = x - 12; column < x + 12; ++column) some += pixels.at(column, row).a > 60;
        return some;
    };
    points(2, "[0,36,400,500]", "[]");
    expect(drawn(200, 236) == 0);
    points(3, "[0,36,400,500]", R"([{"who":"agent:ada","at":[200,236],"window":1,"does":"drag","steps":2}])");
    expect(drawn(200, 236) > 20) << drawn(200, 236);
    // Its act goes on record, which is of the window: the pointer stays at the place in it.
    table.desk.answers["desktop.log"] = R"({"last":9,"log":[{"number":9,"actor":"agent:ada","name":"ada","operation":"desktop.input","words":"work in “A letter”","outcome":"done","done":true,"text":"","window":1,"at":36001}]})";
    points(3, "[0,36,400,500]", R"([{"who":"agent:ada","at":[200,236],"window":1,"does":null,"steps":3}])", 9);
    table.over.settle(omui::seconds(1));
    expect(drawn(200, 236) > 4 && drawn(200, 286) == 0) << drawn(200, 236) << " " << drawn(200, 286);
    points(4, "[100,36,400,500]", R"([{"who":"agent:ada","at":[300,236],"window":1,"does":null,"steps":3}])");
    table.over.settle(omui::seconds(1));
    expect(drawn(300, 236) > 4 && drawn(200, 236) == 0) << drawn(300, 236) << " " << drawn(200, 236);
    points(5, "[100,36,400,500]", "[]");
    table.over.settle(omui::seconds(1));
    expect(drawn(300, 236) == 0) << drawn(300, 236);
}};

UTest Shell__WhatAnAgentAsksThePersonToLookAt{"Shell.WhatAnAgentAsksThePersonToLookAt", tag{"shell"}, [] {
    Table      table;
    const auto asks = [&](std::uint64_t version, std::string_view look_at) {
        auto now = facts(version, window(1, "A letter", "[0,36,800,564]", true) + "," + window(2, "Dates", "[400,36,400,300]"));
        now.all.set("look_at", omui::parse_json(look_at).value_or(Value{}));
        table.interface.told(std::move(now));
        table.over.settle(omui::seconds(1));
    };
    asks(2, R"([{"number":4,"who":"agent:ada","why":"Two dates do not agree","window":2,"at":[10,20,100,40],"stays":true}])");
    expect(table.shows("Two dates do not agree") && table.shows("ada"));
    // Outlined where it is, and only its edge.
    const auto& pixels = table.over.pixels();
    expect(pixels.at(460, 57).a > 200 && pixels.at(460, 76).a == 0) << pixels.at(460, 57).a;
    // Gone to by a press, which says that it was seen.
    const auto press = [&](std::string_view part) {
        for (const auto& node : table.over.tree().snapshot().nodes)
            if (node.id.ends_with(part)) return table.over.click(node.id);
        return false;
    };
    expect(press("notices.each.show"));
    expect(table.desk.times(R"("op":"desktop.focus")") == 1 && table.desk.times(R"("op":"desktop.looked","number":4)") == 1);
    asks(3, "[]");
    expect(!table.shows("Two dates do not agree") && table.over.pixels().at(460, 57).a == 0);
    // The person closes the window in front by their own hand: the desktop is told that they said so.
    const auto* const closes = omui::palette::command_set("desktop").find("close");
    expect(fatal(closes != nullptr));
    const omui::Actor person{"person", {}, {}}, ada{"agent", "ada", {}};
    expect(!omui::palette::command_set("desktop").run(*closes, Value{}, "yes", ada).ok) << "nobody does it in their stead";
    expect(omui::palette::command_set("desktop").run(*closes, Value{}, {}, person).ok);
    expect(table.desk.asked.back().contains(R"("op":"desktop.close")") && table.desk.asked.back().contains(R"("answer":"yes")")) << table.desk.asked.back();
    // Something said to whoever works here is a remark at the window in front.
    auto&       set = omui::palette::command_set("desktop");
    const auto* remark = set.find("remark");
    expect(fatal(remark != nullptr));
    expect(remark->title.contains("A letter")) << remark->title;
    expect(set.run(*remark, Value{}.set("text", std::string("The second is right")), {}, person).ok);
    expect(table.desk.times(R"("op":"annotate","subject":"desktop","at":"window/1","text":"The second is right")") == 1) << table.desk.asked.back();
}};

UTest Shell__TheDesktopAsItWas{"Shell.TheDesktopAsItWas", tag{"shell"}, [] {
    Table table;
    table.desk.answers[R"("op":"desktop.past"})"] = R"({"moments":[{"version":1,"at":35990,"log":0},{"version":2,"at":35995,"log":0},{"version":3,"at":36000,"log":0}]})";
    table.desk.answers[R"("op":"desktop.past","version":3)"] = std::format(R"({{"screen":[800,600],"windows":[{}]}})", window(1, "Third", "[0,36,400,564]", true));
    table.desk.answers[R"("op":"desktop.past","version":1)"] = std::format(R"({{"screen":[800,600],"windows":[{}]}})", window(1, "First", "[400,36,400,564]", true));
    expect(table.does("interface.open", Value{}.set("view", std::string("replay"))));
    table.over.settle(omui::seconds(1));
    expect(table.shows("Third") && table.over.text("replay.when") == "10:00:00") << table.over.text("replay.when");
    expect(table.does("interface.moment", Value{}.set("to", 0)));
    table.over.settle(omui::seconds(1));
    expect(table.shows("First") && !table.shows("Third") && table.over.text("replay.when") == "09:59:50");
    // Played, it comes to the last and stops there.
    expect(table.does("interface.play", Value{}));
    table.over.advance(omui::seconds(4));
    expect(table.shows("Third")) << table.over.text("replay.when");
}};

UTest Shell__OneThatIsWrongIsOneAlone{"Shell.OneThatIsWrongIsOneAlone", tag{"shell"}, [] {
    const auto folder = std::filesystem::temp_directory_path() / "odesk-shell-plugins";
    std::filesystem::remove_all(folder);
    std::filesystem::copy(plugins(), folder, std::filesystem::copy_options::recursive);
    std::filesystem::create_directories(folder / "wrong" / "ui");
    std::ofstream{folder / "wrong" / "wrong.app.xdef.ts"} << R"(import { defineApp } from "omui/define";
export default defineApp({ name: "wrong", summary: "Its view does not read", version: "0.1.0", places: { desk: { views: [{ id: "wrong", view: "ui/wrong.view.xdef.ts" }] } }, effects: ["read"] });)";
    std::ofstream{folder / "wrong" / "ui" / "wrong.view.xdef.ts"} << "export default 1 +;";
    Table table{{folder}};
    expect(!table.interface.troubles().empty() && std::ranges::all_of(table.interface.troubles(), [](const auto& what) { return what.contains("wrong"); })) << (table.interface.troubles().empty() ? "" : table.interface.troubles().back());
    expect(table.over.text("bar.time") == "10:00") << "the others stand";
    std::filesystem::remove_all(folder);
}};

// Each plugin by the suite that every program's plugins are held to, in a room that gives what this one gives.
static const bool held = [] {
    know_components();
    const workbench::cts::Given given{.signals = {"state", "time", "open", "room", "then"}, .models = {"windows", "workspaces", "programs", "agents", "log", "past", "notices"}, .places = {}};
    for (const auto name : {"bar", "find", "ground", "watch", "replay", "notices"})
        workbench::cts::declare({.directory = plugins() / name, .provided = {}, .room = {.options = [] { return workbench::HostOptions{.product = "odesk", .gives = {"desk@1"}}; }, .beside = {}, .given = given}});
    return true;
}();
