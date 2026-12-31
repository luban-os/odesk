// odesk.shell: the interface over a desktop that is a stand-in — it is told facts and asked nothing it does not answer —,
// drawn without a screen: what a person sees is the facts, what they press is an operation, and what is under way moves.
import std;
import mcpplibs.mtest;
import meng.agent;
import mlibs.base64;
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
    std::string                                         late;       // what contains this is answered when `answers_now` is called
    std::vector<std::function<void()>>                  owed;
    void ask(std::string line, std::function<void(const Answer&)> then) override {
        asked.push_back(line);
        if (!then) return;
        Value said;
        for (const auto& [begins, data] : answers)
            if (line.contains(begins)) {
                said = omui::parse_json(data).value_or(Value{});
                break;
            }
        const auto answer = [then = std::move(then), said = std::move(said)] { then({.done = true, .data = said, .error = {}}); };
        if (!late.empty() && line.contains(late)) return owed.push_back(answer);
        answer();
    }
    void answers_now() {
        for (const auto& each : std::exchange(owed, {})) each();
    }
    void present(std::uint64_t version, std::vector<Drawn> windows) override { presented.emplace_back(version, std::move(windows)); }
    std::optional<bool> follows;                                           // the pointer: and where it is
    void follow_pointer(bool places) override { follows = places; }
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

UTest Shell__AWindowThatFillsTheScreenHasAllOfIt{"Shell.AWindowThatFillsTheScreenHasAllOfIt", tag{"shell"}, [] {
    Table      table;
    const auto told = [&](std::uint64_t version, std::string_view as, int screen, std::string_view view = "workspace") {
        auto all = facts(version, window(1, "A film", "[0,0,800,600]", true), 0, view).all;
        auto windows = *all.get("windows")->list();
        windows[0].set("as", std::string(as)).set("screen", screen);
        all.set("windows", Value(std::move(windows))).set("screens", *omui::parse_json(R"([{"screen":1,"density":1},{"screen":2,"density":1}])"));
        table.interface.told(*facts_of(std::move(all)));
        table.over.settle(omui::seconds(1));
    };
    const auto there = [&] { return table.over.find("bar.strip").valid(); };
    expect(there());
    told(2, "fullscreen", 1);
    expect(!there() && table.over.pixels().at(400, 2).a == 0) << "nothing is drawn over it";
    // What a person opens is there with its bar, and goes with it.
    expect(table.does("interface.open", Value{}.set("view", std::string("find"))) && there());
    expect(table.does("interface.close") && !there());
    // Upon another screen, or seen upon the whole plane, it is in nobody's way.
    told(3, "fullscreen", 2);
    expect(there());
    told(4, "fullscreen", 1, "wuxian");
    expect(there());
    told(5, "fullscreen", 1), told(6, "placed", 1);
    expect(there() && table.over.text("bar.front.title") == "A letter");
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
    const auto edited = asks(R"x({"op":"plugin.edit","path":"bar/ui/bar.ts","find":"time.text","put":"fmt(\"at {}\", time.text)"})x");
    expect(edited.exit_code == 0 && table.over.text("bar.time") == "at 10:00") << table.over.text("bar.time") << all(edited);
    // What would not be shown is refused and says why; nothing is another.
    const auto refused = asks(R"({"op":"plugin.edit","path":"bar/ui/bar.ts","find":"time.text","put":"hour.text"})");
    expect(refused.exit_code != 0 && all(refused).contains("hour") && table.over.text("bar.time") == "at 10:00") << all(refused);
    expect(table.interface.troubles().empty()) << "and the person is not troubled with it";
    // A plugin nobody shipped stands where it says, and goes with its undo.
    const auto made = asks(R"({"op":"plugin.edit","files":{"corner/corner.app.xdef.ts":"import { defineApp } from \"omui/define\";\nexport default defineApp({ name: \"corner\", version: \"0.1.0\", places: { desk: { notices: [{ id: \"corner\", view: \"ui/corner.ts\" }] } }, effects: [\"read\"] });\n","corner/ui/corner.ts":"import { given, text, view } from \"openmui\";\nexport default view(\"corner\", text({ id: \"corner.words\", text: given(\"state\", {}).front.title }));\n"}})");
    expect(made.exit_code == 0 && table.over.text("corner.words") == "A letter") << all(made);
    expect(asks(R"({"op":"undo"})").exit_code == 0 && table.over.bounds("corner.words").width == 0) << "it is gone";
    // On a branch the bar and the workspaces are others; back on the first, the desktop is asked to stand as it did there.
    table.interface.told(facts(20, window(1, "A letter", "[0,36,400,300]", true)));
    expect(asks(R"({"op":"plugin.history.branch","name":"trial"})").exit_code == 0 && asks(R"({"op":"plugin.history.switch","to":"trial"})").exit_code == 0);
    expect(asks(R"({"op":"plugin.edit","path":"bar/ui/bar.ts","find":"at {}","put":"now {}"})").exit_code == 0 && table.over.text("bar.time") == "now 10:00") << table.over.text("bar.time");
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
    // And it stands among what was done lately, not only beside the one who did it.
    expect(!table.over.find("watch.nothing").valid()) << "the list of what was done is empty";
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

// Over a socket an answer comes later: the record moves on again while the reading of it is under way.
UTest Shell__TheRecordReadTwiceIsListedOnce{"Shell.TheRecordReadTwiceIsListedOnce", tag{"shell"}, [] {
    Table table;
    table.desk.answers["desktop.log"] = R"({"last":8,"log":[{"number":7,"actor":"agent:ada","name":"ada","words":"Bring the window “A letter” to the front","outcome":"done","done":true,"text":"","window":1,"at":35990},{"number":8,"actor":"agent:ada","name":"ada","words":"Close the window “A list”","outcome":"done","done":true,"text":"","window":0,"at":35991}]})";
    table.desk.late = "desktop.log";
    table.interface.told(facts(2, window(1, "A letter", "[0,36,800,564]", true), 7));
    table.interface.told(facts(3, window(1, "A letter", "[0,36,800,564]", true), 8));
    expect(table.desk.times("desktop.log") == 2);
    table.desk.answers_now();
    table.over.settle(omui::seconds(1));
    expect(table.over.click("bar.agents"));
    table.over.settle(omui::seconds(1));
    expect(!table.over.find("watch.nothing").valid() && table.shows("Close the window “A list”")) << "what was done is listed";
    expect(table.interface.troubles().empty()) << (table.interface.troubles().empty() ? "" : table.interface.troubles().front());
}};

// Whatever view a person opens goes by Escape, as what finds does.
UTest Shell__EscapeShutsAView{"Shell.EscapeShutsAView", tag{"shell"}, [] {
    Table table;
    for (const auto& [view, part] : {std::pair{"replay", "replay.card"}, {"watch", "watch.panel"}}) {
        expect(table.does("interface.open", Value{}.set("view", std::string(view))) && table.over.find(part).valid()) << view << " is open";
        table.over.key(omui::Key::escape);
        table.over.settle(omui::seconds(1));
        expect(!table.over.find(part).valid()) << view << " is shut";
    }
    expect(table.desk.times(R"("on":false)") == 2) << "and the keys are the windows' again";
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
    expect(drawn(200, 236) > 4 && drawn(200, 300) == 0) << drawn(200, 236) << " " << drawn(200, 300);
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
export default defineApp({ name: "wrong", summary: "Its view does not read", version: "0.1.0", places: { desk: { views: [{ id: "wrong", view: "ui/wrong.ts" }] } }, effects: ["read"] });)";
    std::ofstream{folder / "wrong" / "ui" / "wrong.ts"} << "export default 1 +;";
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

namespace {

// The pictures of the pointer the desktop was given, the last of each name upon screens of a density.
struct PointerPictures {
    struct Picture { int width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 }; std::vector<std::uint8_t> bytes; bool operator==(const Picture&) const = default; };
    std::map<std::pair<double, std::string>, Picture> all;
    std::map<std::string, int>                        given;               // how often, at any
    bool                                              moves { false };
    explicit PointerPictures(const StandIn& desk) {
        for (const auto& line : desk.asked) {
            if (!line.contains(R"("op":"interface.pointers")")) continue;
            const auto said = omui::parse_json(line).value_or(Value{});
            if (said.get("whole")->as_bool()) all.clear();
            moves = said.get("moves")->as_bool();
            for (const auto& each : *said.get("pictures")->list()) {
                const auto two = [&](std::string_view key) { const auto& list = *each.get(key)->list(); return std::pair{static_cast<int>(list[0].as_int()), static_cast<int>(list[1].as_int())}; };
                const auto [width, height] = two("size");
                const auto [hot_x, hot_y] = two("hot");
                const auto name = std::string(each.get("name")->as_string());
                all.insert_or_assign({said.get("scale")->as_double(), name}, Picture{width, height, hot_x, hot_y, mlibs::base64::decode(each.get("base64")->as_string()).value()});
                ++given[name];
            }
        }
    }
};

}  // namespace

UTest Pointer__IsAViewDrawnForEveryNameAndDensity{"Pointer.IsAViewDrawnForEveryNameAndDensity", tag{"shell"}, [] {
    Table table;
    expect(table.desk.follows == false) << "what it is, and not where: nothing here goes along with it";
    table.over.advance(omui::seconds(2));
    const PointerPictures first(table.desk);
    expect(first.all.size() == 15u && first.moves) << first.all.size();
    for (const auto& [name, times] : first.given) expect(times == 1) << name << "drawn again and again, as each of the plugins came" << times;
    for (const auto& [of, picture] : first.all) {
        expect(picture.width > 8 && picture.width <= 40 && picture.height > 8 && picture.height <= 40 && picture.bytes.size() == static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height) * 4) << of.second << picture.width << picture.height;
        // Something is drawn at the place that points, or right beside it.
        bool near = false;
        for (int y = std::max(0, picture.hot_y - 2); y < std::min(picture.height, picture.hot_y + 3); ++y)
            for (int x = std::max(0, picture.hot_x - 2); x < std::min(picture.width, picture.hot_x + 3); ++x) near = near || picture.bytes[static_cast<std::size_t>(y * picture.width + x) * 4 + 3] > 60;
        expect(near || of.second == "wait") << of.second;
    }
    for (const auto& [of, picture] : first.all)
        expect(std::ranges::count_if(first.all, [&](const auto& other) { return other.second == picture; }) == 1) << of.second << "is like another";
    // Upon a denser screen beside, drawn for that; the ones there were are what they were.
    auto two = facts(2, window(1, "A letter", "[0,36,800,564]", true)).all;
    two.set("screens", *omui::parse_json(R"([{"screen":1,"density":1},{"screen":2,"density":2}])"));
    table.interface.told(*facts_of(std::move(two)));
    table.over.advance(omui::seconds(2));
    const PointerPictures second(table.desk);
    expect(second.all.size() == 30u) << second.all.size();
    const auto &small = second.all.at({1, "default"}), &large = second.all.at({2, "default"});
    expect(small == first.all.at({1, "default"}) && std::abs(large.width - 2 * small.width) <= 2 && std::abs(large.hot_x - 2 * small.hot_x) <= 1) << small.width << large.width;
    if (const auto into = std::getenv("ODESK_POINTERS"); into && *into)
        for (const auto& [of, picture] : second.all) {
            std::ofstream out(std::filesystem::path(into) / std::format("{}-{}.bgra", of.second, of.first), std::ios::binary);
            out << picture.width << ' ' << picture.height << ' ' << picture.hot_x << ' ' << picture.hot_y << '\n';
            out.write(reinterpret_cast<const char*>(picture.bytes.data()), static_cast<std::streamsize>(picture.bytes.size()));
        }
}};

UTest Pointer__GoesFromOneToAnotherAndRests{"Pointer.GoesFromOneToAnotherAndRests", tag{"shell"}, [] {
    Table table;
    table.over.advance(omui::seconds(2));
    const PointerPictures rest(table.desk);
    const auto now = [&](std::string name, bool pressed = false, bool sought = false) { table.interface.told(PointerNow{.name = std::move(name), .pressed = pressed, .sought = sought}); };
    // The way to a hand: several pictures of it, the last the one at rest.
    now("pointer"), table.over.advance(omui::seconds(1.5));
    PointerPictures then(table.desk);
    const int ways = then.given["pointer"] - 1;
    expect(ways > 3) << ways;
    expect(then.all == rest.all) << "as they were at rest";
    // Pressed it is smaller, looked for it is larger; let go of it is as it was.
    now("pointer", true), table.over.advance(omui::seconds(1.5));
    const auto pressed = PointerPictures(table.desk).all.at({1, "pointer"});
    expect(pressed.height < rest.all.at({1, "pointer"}).height);
    // What points stays where it is: an arrow's tip in its corner, however large.
    for (const auto& [presses, seeks] : {std::pair{false, false}, {true, false}, {false, true}}) {
        now("default", presses, seeks), table.over.advance(omui::seconds(1.5));
        const auto arrow = PointerPictures(table.desk).all.at({1, "default"});
        expect(arrow.hot_x <= 4 && arrow.hot_y <= 4) << arrow.hot_x << arrow.hot_y;
    }
    now("pointer", false, true), table.over.advance(omui::seconds(1.5));
    expect(PointerPictures(table.desk).all.at({1, "pointer"}).height > 2.2 * rest.all.at({1, "pointer"}).height) << "whole";
    // Another before that came to its end: the hand's is put back.
    now("text"), table.over.advance(omui::seconds(1.5));
    const PointerPictures again(table.desk);
    for (const auto& [of, picture] : rest.all) {
        const auto& is = again.all.at(of);
        int most = 0;
        for (std::size_t at = 0; is.bytes.size() == picture.bytes.size() && at < is.bytes.size(); ++at) most = std::max(most, std::abs(is.bytes[at] - picture.bytes[at]));
        expect(is == picture) << of.second << is.width << "×" << is.height << "at" << is.hot_x << is.hot_y << "was" << picture.width << "×" << picture.height << "at" << picture.hot_x << picture.hot_y << "apart by" << most;
    }
    // One that its program drew is none of ours; and one that nothing moves in asks nothing more of the desktop.
    now(""), table.over.advance(omui::seconds(0.5));
    const auto asked = table.desk.asked.size();
    table.over.advance(omui::seconds(2));
    expect(table.desk.asked.size() == asked);
    // Waiting goes on for as long as it lasts.
    now("wait"), table.over.advance(omui::seconds(1));
    expect(PointerPictures(table.desk).given["wait"] > 30);
}};

UTest Pointer__IsDesignedAsTheDesktopRuns{"Pointer.IsDesignedAsTheDesktopRuns", tag{"shell"}, [] {
    const auto own = temp_dir() / "own-interface";
    std::error_code failed;
    std::filesystem::remove_all(own, failed);
    std::map<std::pair<double, std::string>, PointerPictures::Picture> designed;
    {
        Table table{{plugins()}, own};
        table.over.advance(omui::seconds(2));
        const auto shipped = PointerPictures(table.desk).all;
        meng::agent::SubjectSession ada{{table.interface.design()}, {.actor = {openas::Kind::agent, "ada", {}}, .changes = std::make_shared<meng::agent::Changes>()}};
        const auto asks = [&](std::string_view line) {
            const auto answered = meng::agent::answer_to(ada, line);
            table.over.advance(omui::seconds(2));
            return std::pair{answered.exit_code == 0, answered.records | std::views::join | std::ranges::to<std::string>()};
        };
        // What nobody could point with is refused before a person has it, and says why.
        const auto pale = asks(R"x({"op":"plugin.edit","path":"pointer/ui/pointer.ts","find":"select(theirs, \"#ffffff\", \"#1b1e25\")","put":"\"#ffffff\""})x");
        expect(!pale.first && pale.second.contains("the pointer `default`") && pale.second.contains("an edge")) << pale.second;
        const auto beside = asks(R"x({"op":"plugin.edit","path":"pointer/ui/pointer.ts","find":"L8.4 4.6 Z\", at: [12, 12]","put":"L8.4 4.6 Z\", at: [40, 40]"})x");
        expect(!beside.first && beside.second.contains("the pointer `text`") && beside.second.contains("pointer.hot")) << beside.second;
        const auto small = asks(R"x({"op":"plugin.edit","path":"pointer/ui/pointer.ts","find":"pointer.pressed, 0.88","put":"pointer.pressed, 0.1"})x");
        expect(!small.first && small.second.contains("pressed") && small.second.contains("solid")) << small.second;
        expect(PointerPictures(table.desk).all == shipped && table.interface.troubles().empty()) << "and what a person has is what it was";
        // Another colour: every one that has it is drawn again.
        const auto amber = asks(R"x({"op":"plugin.edit","path":"pointer/ui/pointer.ts","find":"pointer.ink, \"#ffffff\")","put":"pointer.ink, \"#ffb020\")"})x");
        designed = PointerPictures(table.desk).all;
        expect(amber.first && designed.size() == 15u && designed.at({1, "default"}) != shipped.at({1, "default"})) << amber.second << designed.size();
        // Rings where a person presses, over everything and beneath no hand: then, and only then, the interface goes along with it.
        const auto rings = asks(R"x({"op":"plugin.edit","files":{"rings/rings.app.xdef.ts":"import { defineApp } from \"omui/define\";\nexport default defineApp({ name: \"rings\", version: \"0.1.0\", places: { desk: { pointer_effects: [{ id: \"rings\", view: \"ui/rings.ts\" }] } }, effects: [\"read\"] });\n","rings/ui/rings.ts":"import { box, given, stack, view, when } from \"openmui\";\nconst pointer = given(\"pointer\", { name: \"\", pressed: false, sought: false, x: 0, y: 0 });\nexport default view(\"rings\", stack({ id: \"rings\", width: \"100%\", height: \"100%\" }, [when(pointer.pressed, box({ id: \"rings.one\", position: \"absolute\", left: pointer.x.sub(12), top: pointer.y.sub(12), width: 24, height: 24, radius: 12, borderColor: \"accent\", borderWidth: 2 }))]));\n"}})x");
        expect(rings.first && table.desk.follows == true) << rings.second;
        table.interface.told(PointerNow{.name = "default", .pressed = true, .x = 300, .y = 200}), table.over.advance(omui::seconds(1));
        const auto ring = table.over.bounds("rings.one");
        expect(std::abs(ring.x - 288) < 1 && std::abs(ring.y - 188) < 1) << ring.x << ring.y;
        expect(asks(R"({"op":"undo"})").first && table.desk.follows == false) << "with none of them, it does not";
    }
    // The next time the desktop starts it is there.
    Table again{{plugins()}, own};
    again.over.advance(omui::seconds(2));
    expect(PointerPictures(again.desk).all == designed);
}};

UTest Pointer__AnAgentsIsTheSameInItsColour{"Pointer.AnAgentsIsTheSameInItsColour", tag{"shell"}, [] {
    const auto own = temp_dir() / "own-interface";
    std::error_code failed;
    std::filesystem::remove_all(own, failed);
    Table table{{plugins()}, own};
    auto all = facts(2, window(1, "A letter", "[0,36,800,564]", true)).all;
    all.set("participants", *omui::parse_json(R"([{"who":"agent:ada","window":1,"at":[400,300],"does":""}])"));
    table.interface.told(*facts_of(std::move(all)));
    table.over.advance(omui::seconds(1.5));
    const auto figure = [&] { return table.over.runtime().theme().mark("pointer", "agent:ada").figure; };
    expect(figure().picture.starts_with("image:") && figure().box.height > 16 && figure().box.height < 32) << figure().picture << figure().box.height;
    const auto ink = table.over.runtime().theme().color("agent", omui::Color::hex(0x0891b2));      // the first of them
    const auto inside = table.over.pixels().at(404, 310);
    expect(std::abs(inside.r - ink.r * 255) < 3 && std::abs(inside.g - ink.g * 255) < 3 && std::abs(inside.b - ink.b * 255) < 3) << "what is within its edge has the agent's colour" << inside.r << inside.g << inside.b;
    // Of another design it is that one at once.
    const auto before = figure().box;
    meng::agent::SubjectSession ada{{table.interface.design()}, {.actor = {openas::Kind::agent, "ada", {}}, .changes = std::make_shared<meng::agent::Changes>()}};
    const auto larger = meng::agent::answer_to(ada, R"x({"op":"plugin.edit","path":"pointer/ui/pointer.ts","find":"pointer.pressed, 0.88, 1)","put":"pointer.pressed, 0.88, 1.5)"})x");
    table.over.advance(omui::seconds(1));
    expect(larger.exit_code == 0 && figure().box.height > before.height * 1.4) << figure().box.height;
    if (const auto into = std::getenv("ODESK_POINTERS"); into && *into) (void)table.over.save_png(std::filesystem::path(into) / "agent.png");
}};

// Pressed, looked for, let go of: it grows and shrinks a little with each picture, about the place that points.
UTest Pointer__WhatPointsStaysWhereItIs{"Pointer.WhatPointsStaysWhereItIs", tag{"shell"}, [] {
    Table table;
    table.over.advance(omui::seconds(2));
    int height = PointerPictures(table.desk).all.at({1, "default"}).height;
    for (const auto& [pressed, sought] : {std::pair{false, true}, {false, false}, {true, false}, {false, false}}) {
        std::vector<PointerPictures::Picture> way;
        for (int frame = 0; frame < 30; ++frame) {
            table.desk.asked.clear();
            if (frame == 0) table.interface.told(PointerNow{.name = "default", .pressed = pressed, .sought = sought});
            else table.over.step();
            for (const auto& [of, picture] : PointerPictures(table.desk).all) way.push_back(picture);
        }
        expect(fatal(way.size() > 4)) << way.size();
        const bool grows = way.back().height > height;
        for (const auto& picture : way) {
            expect(picture.hot_x <= 4 && picture.hot_y <= 4) << picture.hot_x << picture.hot_y;
            expect(grows ? picture.height >= height : picture.height <= height) << picture.height << "after" << height;
            height = picture.height;
        }
    }
}};

UTest Pointer__WithoutThePluginIsTheSystems{"Pointer.WithoutThePluginIsTheSystems", tag{"shell"}, [] {
    const auto folder = std::filesystem::temp_directory_path() / "odesk-shell-no-pointer";
    std::filesystem::remove_all(folder), std::filesystem::create_directories(folder);
    std::filesystem::copy(plugins() / "ground", folder / "ground", std::filesystem::copy_options::recursive);
    {
        Table table{{folder}};
        table.over.advance(omui::seconds(1));
        expect(!table.desk.follows && table.desk.times("interface.pointers") == 0u);
    }
    std::filesystem::remove_all(folder);
}};
