// odesk.agent: a desktop operated by requests alone, as an agent that knows nothing of it does: found by `subjects` and
// `describe`, read, changed, taken back, asked about; two programs upon it, each a conversation of its own.
import std;
import nlohmann.json;
import mcpplibs.mtest;
import odesk.agent;
import odesk.client;
import odesk.core;
import opendesk.conformance;
import osal.client;
import osal.headless;
import opensal.surface;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
using Json = nlohmann::json;

namespace {

bool sooner(auto is_so) {
    for (int i = 0; i < 1000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

// A program with one window, all of one colour, that notes the text and the clicks it gets.
struct Program {
    std::shared_ptr<osal::client::Surfaces> to;
    std::unique_ptr<osal::client::Window>   window;
    std::string                             text;
    int                                     clicks { 0 };
    bool                                    asked { false };
    std::shared_ptr<openhal::link::End>     reader;     // one who reads what it means
    std::string                             reads;      // who, and the most they may do
    std::mutex                              mutex;
    std::jthread                            answers;
    std::jthread                            runs;

    Program(odesk::Desktop& desktop, std::string title, std::uint32_t colour, std::string actor = {}) {
        auto ends = openhal::link::End::pair();
        expect(fatal(ends.has_value()));
        desktop.admit(std::move(ends->second), {.name = title + "-program", .actor = std::move(actor), .confined = {}});
        auto met = osal::client::Surfaces::at({std::move(ends->first), nullptr});
        expect(fatal(met.has_value()));
        to = *std::move(met);
        window = std::make_unique<osal::client::Window>(to, opensal::surface::Open{.title = title, .width = 300, .height = 200});
        to->say(opensal::surface::Typing{.surface = window->number(), .wanted = true, .width = 1, .height = 16});
        runs = std::jthread([this, colour](std::stop_token ends) {
            std::uint32_t drawn = 0;
            while (!ends.stop_requested() && !to->over()) {
                std::vector<openhal::link::Held> handles;
                if (const auto message = to->wait(20ms, &handles)) {
                    if (const auto* r = std::get_if<opensal::surface::Reader>(&*message); r && !handles.empty()) answers_to(*r, handles.front().release().h);
                    const std::lock_guard held(mutex);
                    window->hear(*message);
                    if (const auto* t = std::get_if<opensal::surface::Text>(&*message); t && t->typed) text += t->text;
                    if (const auto* p = std::get_if<opensal::surface::Pointer>(&*message)) clicks += p->does == opensal::surface::Does::presses;
                    if (std::holds_alternative<opensal::surface::Asked>(*message)) asked = true;
                }
                if (window->state().size != drawn)
                    if (const auto canvas = window->next()) {
                        for (std::uint32_t y = 0; y < canvas->height; ++y) std::fill_n(canvas->row(y), canvas->width, colour);
                        window->show(), drawn = window->state().size;
                    }
            }
        });
        expect(fatal(sooner([&] { return std::ranges::any_of(desktop.facts().windows, [&](const auto& w) { return w.title == title && w.frames > 0; }); }))) << title;
    }
    // A subject of its own words: every request is answered with who asks and what they asked, a word at a time.
    void answers_to(const opensal::surface::Reader& r, std::uintptr_t connection) {
        const std::lock_guard held(mutex);
        reads = std::format("{} {}", r.who, std::to_underlying(r.most));
        reader = std::make_shared<openhal::link::End>(connection);
        answers = std::jthread([end = reader] {
            while (const auto received = end->receive()) {
                const auto asked = Json::parse(std::string(reinterpret_cast<const char*>(received->bytes.data()), received->bytes.size()));
                if (asked["op"] == "silence") continue;
                const std::string said = Json{{"re", asked["id"]}, {"kind", "data"}, {"data", {{"heard", asked["op"]}}}}.dump() + "\n" + Json{{"re", asked["id"]}, {"kind", "result"}, {"exitCode", 0}}.dump() + "\n";
                for (std::size_t at = 0; at < said.size(); at += 7) end->send(std::as_bytes(std::span(said).subspan(at, std::min<std::size_t>(7, said.size() - at))));
            }
        });
    }
    ~Program() {
        runs = {};
        if (reader) reader->shut();
    }
    auto told(auto Program::* what) {
        const std::lock_guard held(mutex);
        return this->*what;
    }
};

struct Table {
    osal::Headless                              person;
    std::unique_ptr<odesk::Desktop>             desktop;
    std::jthread                                turns;
    std::unique_ptr<odesk::agent::DesktopSubject> subject;
    std::unique_ptr<meng::agent::SubjectSession>  session;

    Table() {
        odesk::layout::Options layout;
        layout.rule = odesk::layout::Rule::stack;
        auto made = odesk::Desktop::upon(person.stage(), {.layout = layout});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        desktop = *std::move(made);
        turns = std::jthread([this](std::stop_token ends) {
            while (!ends.stop_requested() && desktop->turn(50ms)) {}
        });
        subject = std::make_unique<odesk::agent::DesktopSubject>(*desktop);
        session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{subject.get()}, meng::agent::SessionOptions{.access = odesk::agent::access(), .actor = {openas::Kind::agent, "ada", {}}});
    }
    // The data of an answer, its result's exit code as `exit`, an error as `error`.
    Json ask(const Json& request) {
        Json out = Json::object();
        const auto answered = meng::agent::answer_to(*session, request.dump(), 5s);
        for (const auto& line : answered.records) {
            const auto record = Json::parse(line);
            if (record["kind"] == "data") out.update(record["data"].is_object() ? record["data"] : Json{{"data", record["data"]}});
            if (record["kind"] == "error") out["error"] = record;
        }
        out["exit"] = answered.exit_code;
        return out;
    }
};

}  // namespace

UTest Agent__ADesktopSaysWhatItIs{"Agent.ADesktopSaysWhatItIs", tag{"agent"}, [] {
    Table table;
    expect(table.ask({{"op", "subjects"}}).dump().contains("desktop"));
    const auto brief = table.ask({{"op", "describe"}, {"subject", "desktop"}}).dump();
    expect(brief.contains("desktop.state") && brief.contains("look-around")) << brief;
    // What an agent looks for in its own words is found.
    const auto found = table.ask({{"op", "find"}, {"q", "put two windows side by side"}}).dump();
    expect(found.contains("side-by-side") || found.contains("desktop.move")) << found;
}};

UTest Agent__WindowsAreReadMovedAndTakenBack{"Agent.WindowsAreReadMovedAndTakenBack", tag{"agent"}, [] {
    Table   table;
    Program notes{*table.desktop, "Notes", 0xffff0000, "agent:dev"}, mail{*table.desktop, "Mail", 0xff00ff00};
    const auto state = table.ask({{"op", "desktop.state"}});
    expect(fatal(state["windows"].size() == 2)) << state.dump();
    expect(state["programs"][0]["actor"] == "agent:dev" && state["windows"][1]["focused"] == true && state["windows"][0]["program"] == "Notes-program");
    expect(table.ask({{"op", "desktop.state"}, {"since", state["version"]}})["same"] == true) << "nothing is said twice";
    const auto notes_number = table.ask({{"op", "desktop.find"}, {"words", "notes"}})["windows"][0]["window"].get<int>();
    const auto focused = table.ask({{"op", "desktop.focus"}, {"window", notes_number}});
    expect(focused["exit"] == 0 && focused["window"]["focused"] == true && focused["undo"]["window"] == state["windows"][1]["window"]) << focused.dump();
    // Each change, taken back by what its answer gave.
    const auto before = table.ask({{"op", "desktop.state"}})["windows"][0];
    for (const Json& change : {Json{{"op", "desktop.place"}, {"window", notes_number}, {"at", {40, 50, 360, 280}}}, Json{{"op", "desktop.stand"}, {"window", notes_number}, {"as", "maximized"}},
                               Json{{"op", "desktop.stand"}, {"window", notes_number}, {"as", "put_away"}}, Json{{"op", "desktop.move"}, {"window", notes_number}, {"workspace", 4}}}) {
        const auto done = table.ask(change);
        expect(done["exit"] == 0 && done["window"] != before) << done.dump();
        expect(table.ask(done["undo"])["exit"] == 0);
        table.ask({{"op", "desktop.focus"}, {"window", notes_number}});
        const auto after = table.ask({{"op", "desktop.state"}})["windows"][0];
        expect(after == before) << change.dump() << " left " << after.dump() << " of " << before.dump();
    }
    const auto none = table.ask({{"op", "desktop.focus"}, {"window", 99}});
    expect(none["exit"] != 0 && none["error"].dump().contains("desktop.state")) << "and a way out where there is no such window: " << none.dump();
}};

UTest Agent__WhatCannotBeTakenBackIsAskedAbout{"Agent.WhatCannotBeTakenBackIsAskedAbout", tag{"agent"}, [] {
    Table   table;
    Program notes{*table.desktop, "Notes", 0xffff0000};
    const auto window = table.desktop->facts().windows[0].id;
    const Json close{{"op", "desktop.close"}, {"window", window}};
    const auto asked = table.ask(close);
    expect(asked["exit"] == 2 && !notes.told(&Program::asked)) << asked.dump();
    const Json hand{{"op", "desktop.input"}, {"window", window}, {"does", {{{"point", {30, 30}}}, {{"press", "left"}}, {{"text", "hello"}}}}};
    expect(table.ask(hand)["exit"] == 2) << "and so is a person's hand";
    expect(table.desktop->focus(window));
    // With the person's yes it is done.
    meng::agent::SubjectSession owners({table.subject.get()}, {.access = odesk::agent::access(), .actor = {openas::Kind::person, {}, {}}});
    const auto yes = [&](Json request) {
        request["answer"] = "yes";
        const auto answered = meng::agent::answer_to(owners, request.dump(), 5s);
        expect(answered.exit_code == 0) << std::format("{}", answered.records);
    };
    yes(hand);
    expect(sooner([&] { return notes.told(&Program::clicks) == 1 && notes.told(&Program::text) == "hello"; })) << notes.told(&Program::clicks) << " " << notes.told(&Program::text);
    yes(close);
    expect(sooner([&] { return notes.told(&Program::asked); })) << "the program is asked, and answers itself";
}};

UTest Agent__APictureIsWhatAPersonSees{"Agent.APictureIsWhatAPersonSees", tag{"agent"}, [] {
    Table   table;
    Program notes{*table.desktop, "Notes", 0xffff0000};
    const auto window = table.desktop->facts().windows[0];
    const auto part = table.desktop->picture(window.surfaces[0].at);
    expect(part.width == 300 && part.height == 200 && std::ranges::all_of(part.pixels, [](auto p) { return p == 0xffff0000; }));
    const auto picture = table.ask({{"op", "desktop.picture"}, {"window", window.id}});
    expect(picture["width"] == 300 && picture["height"] == 226 && picture["base64"].get<std::string>().starts_with("iVBORw0KGgo")) << "with its title, as a PNG";
}};

UTest Agent__WhoWaitsIsToldOfWhatIsOther{"Agent.WhoWaitsIsToldOfWhatIsOther", tag{"agent"}, [] {
    Table      table;
    Program    notes{*table.desktop, "Notes", 0xffff0000};
    const auto known = table.ask({{"op", "desktop.state"}})["version"].get<std::uint64_t>();
    const auto nothing = table.ask({{"op", "desktop.wait"}, {"since", known}, {"most", 0.05}});
    expect(nothing["same"] == true && nothing["exit"] == 0) << nothing.dump();
    // Asked first, and answered when it happens.
    std::jthread later{[&] {
        std::this_thread::sleep_for(100ms);
        table.desktop->rename(1, "letters");
    }};
    const auto told = table.ask({{"op", "desktop.wait"}, {"since", known}, {"most", 5}});
    expect(told["version"].get<std::uint64_t>() > known && told["workspaces"][0]["name"] == "letters") << told.dump();
}};

UTest Agent__AProgramIsAskedInItsOwnWords{"Agent.AProgramIsAskedInItsOwnWords", tag{"agent"}, [] {
    Table table;
    Program notes(*table.desktop, "Notes", 0xff204060);
    const auto silent = table.ask({{"op", "desktop.request"}, {"window", 1}, {"says", {{"op", "describe"}}}});
    expect(silent["exit"] == 1 && silent["error"]["code"] == "not-found") << silent.dump();
    notes.to->say(opensal::surface::Speaks{.protocol = "notes@1", .surface = notes.window->number()});
    expect(fatal(sooner([&] { return table.ask({{"op", "desktop.state"}})["programs"][0].value("speaks", "") == "notes@1"; })));

    const auto first = table.ask({{"op", "desktop.request"}, {"window", 1}, {"says", {{"op", "describe"}}}});
    expect(first["exit"] == 0 && first["answers"].size() == 2 && first["answers"][0]["data"]["heard"] == "describe") << first.dump();
    expect(notes.told(&Program::reads).starts_with("agent:ada ")) << notes.told(&Program::reads);
    const auto second = table.ask({{"op", "desktop.request"}, {"window", 1}, {"says", {{"op", "note.list"}}}});
    expect(second["answers"][0]["data"]["heard"] == "note.list") << second.dump();
    expect(table.ask({{"op", "desktop.request"}, {"window", 1}, {"says", {{"op", "x"}, {"actor", "person:kun"}}}})["exit"] == 1) << "in another's name";
    expect(table.ask({{"op", "desktop.request"}, {"window", 1}, {"says", "describe"}})["exit"] == 1);
}};

UTest Agent__AnInterfaceSaysWhereWindowsAre{"Agent.AnInterfaceSaysWhereWindowsAre", tag{"agent"}, [] {
    Table table;
    expect(table.ask({{"op", "interface.present"}, {"version", 1}, {"windows", Json::array()}})["exit"] != 0) << "of no agent's subjects";
    odesk::agent::InterfaceSubject own{*table.desktop};
    table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{table.subject.get(), &own}, meng::agent::SessionOptions{});
    expect(table.ask({{"op", "interface.present"}, {"version", 1}, {"windows", Json::array({Json::array({1, 0, 0, 100, 80, 0.5})})}})["exit"] == 0);
    expect(table.ask({{"op", "interface.present"}, {"version", 1}, {"windows", Json::array({Json::array({1, 0, 0})})}})["exit"] != 0);
    expect(table.ask({{"op", "interface.style"}, {"colours", {{"ground", "#102030"}, {"space", "#102030"}}}})["exit"] == 0);
    expect(table.desktop->style().ground == 0xff102030u);
    expect(table.ask({{"op", "interface.style"}, {"colours", {{"ground", "blue"}}}})["exit"] != 0);
    expect(sooner([&] { return table.desktop->picture(odesk::layout::Rect{2, 2, 4, 4}).pixels[0] == 0xff102030u; })) << std::format("{:x}", table.desktop->picture(odesk::layout::Rect{2, 2, 4, 4}).pixels[0]);
}};

UTest Agent__ThePersonIsAskedAndStopsThem{"Agent.ThePersonIsAskedAndStopsThem", tag{"agent"}, [] {
    using odesk::agent::Role;
    using odesk::Said;
    Table      table;
    Program    letter{*table.desktop, "Letter", 0xffff0000};
    const auto window = table.desktop->facts().windows.front().id;
    odesk::agent::Oversight oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto session_of = [&](openas::Actor actor, Role role) {
        const auto& books = oversight.books();
        return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, role), .actor = actor, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
    };
    const auto as = [&](std::string name, Role role) { table.session = session_of({openas::Kind::agent, std::move(name), {}}, role); };
    // The card's place upon the screen is the core's to know: what a person's hand does there is held by the core's own check.
    const auto question = [&] { return oversight.look(), table.desktop->facts().waiting; };

    as("ada", Role::ordinary);
    expect(table.ask({{"op", "desktop.close"}, {"window", window}})["pending"] == 1);
    expect(question() == 1);
    expect(table.ask({{"op", "desktop.pointed"}, {"why", "to see"}})["exit"] != 0) << "an ordinary agent does not see what a person points at";
    expect(table.ask({{"op", "desktop.go_on"}})["exit"] != 0) << "that is the person's to say";
    expect(oversight.books().approvals->answer(1, true, "once", "person").has_value());
    expect(question() == 0);
    expect(table.ask({{"op", "desktop.close"}, {"window", window}, {"approval", 1}})["exit"] == 0);
    expect(sooner([&] { return letter.told(&Program::asked); }));

    // What was done is there to be read in words, and the desktop as it was.
    oversight.look();
    expect(table.ask({{"op", "desktop.log"}})["log"].dump().contains("Close the window “Letter”"));
    const auto before = table.ask({{"op", "desktop.past"}})["moments"];
    expect(fatal(before.is_array() && !before.empty()));
    table.desktop->rename(1, "letters");
    oversight.look();
    const auto moments = table.ask({{"op", "desktop.past"}})["moments"];
    expect(moments.size() == before.size() + 1 || moments.back()["version"] != before.back()["version"]);
    expect(table.ask({{"op", "desktop.past"}, {"version", moments.back()["version"]}})["workspaces"].dump().contains("letters"));
    expect(table.ask({{"op", "desktop.past"}, {"version", 999999}})["exit"] != 0);

    // An owner proposes, and stops them all without being asked about it.
    as("cy", Role::owner);
    expect(table.ask({{"op", "desktop.state"}})["exit"] == 0);
    expect(table.ask({{"op", "desktop.stand"}, {"window", window}, {"as", "maximized"}})["pending"] == 2) << "what an owner changes it proposes";
    expect(table.ask({{"op", "desktop.stop"}})["exit"] == 0);
    expect(question() == 0 && table.desktop->facts().stopped) << "who waited waits no longer";

    as("eve", Role::admin);
    expect(table.ask({{"op", "desktop.focus"}, {"window", window}})["exit"] != 0) << "who comes while they are stopped is, too";
    expect(table.ask({{"op", "desktop.state"}})["stopped"] == true);
    table.session = session_of({openas::Kind::person, {}, {}}, {});
    expect(table.ask({{"op", "desktop.focus"}, {"window", window}})["exit"] == 0) << "the person is not";
    expect(table.ask({{"op", "desktop.go_on"}})["exit"] == 0 && !table.desktop->facts().stopped);

    // An administrator sees what is pointed at; that it did is on record.
    as("eve", Role::admin);
    const auto seen = table.ask({{"op", "desktop.pointed"}, {"why", "to move it"}});
    expect(seen["exit"] == 0 && seen["typed_to"] == window) << seen.dump();
    expect(std::ranges::any_of(oversight.books().facts->read({}), [](const auto& fact) { return fact.operation == "desktop.pointed" && fact.text == "to move it" && fact.actor.name == "eve"; }));
    // Its own question ends when the time it gave is over.
    expect(table.ask({{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one"}}})["exit"] != 0) << "one answer is none";
    std::vector<Json> records;
    table.session->request(Json{{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one", "two"}}, {"most", 1}}.dump(), [&](std::string_view line) { records.push_back(Json::parse(line)); });
    expect(records.empty() && question() == 1);
    std::this_thread::sleep_for(1100ms);
    expect(question() == 0 && !records.empty() && records.front()["data"]["unanswered"] == true);
}};

UTest Agent__ThePersonIsShownNotTakenThere{"Agent.ThePersonIsShownNotTakenThere", tag{"agent"}, [] {
    using odesk::agent::Role;
    Table      table;
    auto       letter = std::make_unique<Program>(*table.desktop, "Letter", 0xffff0000);
    Program    notes{*table.desktop, "Notes", 0xff00ff00};
    const auto facts = table.desktop->facts();
    const auto window = std::ranges::find(facts.windows, "Letter", &odesk::Facts::Window::title)->id;
    const auto front = std::ranges::find(facts.windows, true, &odesk::Facts::Window::focused)->id;
    odesk::agent::Oversight oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto as = [&](openas::Actor actor, Role role) {
        const auto& books = oversight.books();
        table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, role), .actor = actor, .facts = books.facts, .changes = books.changes, .annotations = books.annotations, .approvals = books.approvals});
    };
    as({openas::Kind::agent, "ada", {}}, Role::ordinary);
    const auto shown = table.ask({{"op", "desktop.look_at"}, {"window", window}, {"at", {10, 20, 100, 40}}, {"why", "Two dates do not agree"}, {"stays", true}});
    expect(shown["exit"] == 0 && shown["undo"]["op"] == "desktop.looked") << shown.dump();
    const auto now = table.ask({{"op", "desktop.state"}});
    expect(now["look_at"].size() == 1 && now["look_at"][0]["who"] == "agent:ada" && now["look_at"][0]["window"] == window && now["look_at"][0]["at"] == Json({10, 20, 100, 40})) << now["look_at"].dump();
    expect(now["front"]["window"] == front) << "nothing was brought forward";
    expect(table.ask({{"op", "desktop.look_at"}, {"window", window}})["exit"] != 0) << "it says why";
    expect(table.ask({{"op", "desktop.look_at"}, {"why", "x"}, {"at", {1, 2}}})["exit"] != 0);
    // Of one who asks, the latest three.
    for (const auto* const why : {"one", "two", "three"}) expect(table.ask({{"op", "desktop.look_at"}, {"why", why}})["exit"] == 0);
    const auto three = table.ask({{"op", "desktop.state"}})["look_at"];
    expect(three.size() == 3 && three[0]["why"] == "one") << three.dump();
    expect(table.ask({{"op", "desktop.looked"}, {"number", three[0]["number"]}})["exit"] == 0 && table.desktop->facts().look_at.size() == 2);
    expect(table.ask({{"op", "desktop.looked"}, {"number", three[0]["number"]}})["exit"] != 0) << "once";

    // What the person says to it is a remark at the window, and whoever waits is told that there is one.
    oversight.look();
    const auto before = table.desktop->facts().remarks;
    as({openas::Kind::person, {}, {}}, {});
    expect(table.ask({{"op", "annotate"}, {"subject", "desktop"}, {"at", std::format("window/{}", window)}, {"text", "The second is right"}})["exit"] == 0);
    oversight.look();
    expect(table.desktop->facts().remarks != before);
    as({openas::Kind::agent, "ada", {}}, Role::ordinary);
    expect(table.ask({{"op", "annotations"}, {"subject", "desktop"}})["annotations"].dump().contains("The second is right"));

    // One about a window goes with the window.
    expect(table.ask({{"op", "desktop.look_at"}, {"window", window}, {"why", "gone soon"}, {"stays", true}})["exit"] == 0);
    letter.reset();
    expect(sooner([&] { return oversight.look(), std::ranges::none_of(table.desktop->facts().look_at, [&](const auto& one) { return one.window == window; }); }));
}};

UTest Agent__AQuestionIsSaidSoThatOneCanDecide{"Agent.AQuestionIsSaidSoThatOneCanDecide", tag{"agent"}, [] {
    const odesk::Facts facts{.windows = {{.id = 3, .run = 1, .title = "A letter"}}, .programs = {{.run = 1, .name = "notes", .actor = {}, .confined = {}}}};
    const auto asked = [&](std::string operation, openas::Effect effect, std::string request, std::string_view locale) {
        return odesk::agent::question_of({.id = 1, .subject = "desktop", .operation = std::move(operation), .request = std::move(request), .actor = {openas::Kind::agent, "ada", {}}, .effect = effect}, facts, locale);
    };
    const auto close = asked("desktop.close", openas::Effect::irreversible, R"({"op":"desktop.close","window":3,"intent":"it is finished"})", "en_US");
    expect(close.what == "Close the window “A letter”" && close.why == "Once done it cannot be taken back.\nada says why: it is finished") << close.what << close.why;
    expect(asked("desktop.dismiss", openas::Effect::irreversible, R"({"op":"desktop.dismiss","program":1})", "zh_CN.UTF-8").what == "让程序 「notes」 离开，连同它的窗口");
    expect(asked("other.thing", openas::Effect::external, R"({"op":"other.thing","of":"it"})", "fr").what.contains("\"of\":\"it\"")) << "what it has no words for is said as it was asked";
    // Every operation that a person may be asked about has words in every language there are.
    for (const auto& entry : odesk::desktop_catalog::catalog)
        for (const auto locale : {"en", "zh"})
            if (const std::string name(entry.operation.name); entry.operation.effect != openas::Effect::read && !name.ends_with(".stop") && !name.ends_with(".go_on"))
                expect(!asked(name, entry.operation.effect, "{}", locale).what.starts_with("desktop.")) << name;
}};

namespace {

// The desktop as opendesk's checks have it: whoever asks has a session of their own, and the person a hand.
struct Held {
    using Who = opendesk::conformance::Who;
    Table                                          table;
    std::vector<std::unique_ptr<Program>>          programs;
    std::vector<std::string>                       titles;
    odesk::agent::Oversight                        oversight{*table.desktop};
    odesk::agent::DesktopSubject                   subject{*table.desktop, &oversight};
    std::array<std::unique_ptr<meng::agent::SubjectSession>, 4> sessions;

    Held() { opens("One"), opens("Two"); }
    bool opens(const std::string& title) {
        programs.push_back(std::make_unique<Program>(*table.desktop, title, 0xff336699)), titles.push_back(title);
        return true;
    }
    bool was_asked_to_close(const std::string& title) {
        for (std::size_t i = 0; i < titles.size(); ++i)
            if (titles[i] == title && programs[i]->told(&Program::asked)) return true;
        return false;
    }
    std::uint32_t own() const { return table.person.windows().front().surface; }
    double        scale() const { return static_cast<double>(table.person.sees(own())->width) / table.desktop->facts().screen.width; }
    bool points_at(const std::string& title) {
        const auto all = table.desktop->facts().windows;
        const auto of = std::ranges::find(all, title, &odesk::Facts::Window::title);
        if (of == all.end()) return false;
        table.desktop->focus(of->id);
        table.person.points(own(), of->at.x + of->at.width / 2, of->at.y + of->at.height / 2);
        return sooner([&] { return table.desktop->pointed().window == of->id; });
    }
    opendesk::conformance::Records asks(Who who, const std::string& request, std::chrono::milliseconds most, const std::function<void()>& meanwhile = {}) {
        using odesk::agent::Role;
        auto& session = sessions[static_cast<std::size_t>(who)];
        if (!session) {
            const auto  actor = who == Who::person ? openas::Actor{openas::Kind::person, {}, {}} : openas::Actor{openas::Kind::agent, who == Who::agent ? "ada" : who == Who::administrator ? "eve" : "cy", {}};
            const auto& books = oversight.books();
            session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, who == Who::administrator ? Role::admin : who == Who::observer ? Role::observer : Role::ordinary),
                                                                    .actor = actor, .facts = books.facts, .changes = books.changes, .annotations = books.annotations, .approvals = books.approvals});
        }
        const auto records = std::make_shared<std::vector<std::string>>();
        session->request(request, [records](std::string_view line) { records->emplace_back(line); });
        const auto until = std::chrono::steady_clock::now() + most;
        while (std::ranges::none_of(*records, [](const auto& line) { return line.contains(R"("kind":"result")"); })) {
            if (std::chrono::steady_clock::now() > until) return std::nullopt;
            oversight.look(), subject.poll(), session->poll();
            if (meanwhile) meanwhile();
            std::this_thread::sleep_for(5ms);
        }
        oversight.look();
        return *records;
    }
    // The last of the choices is at the card's right, below: pressed a little in from the corner of what is drawn there.
    opendesk::conformance::Records answers(Who who, const std::string& request, std::size_t) {
        const auto since = std::chrono::steady_clock::now();
        const auto before = table.desktop->picture();
        bool       pressed = false;
        return asks(who, request, 10s, [&] {
            if (pressed || std::chrono::steady_clock::now() - since < 700ms) return;
            const auto all = table.desktop->picture();
            int        right = 0, bottom = 0;
            for (int row = static_cast<int>(40 * scale()); row < all.height; ++row)
                for (int column = 0; column < all.width; ++column) {
                    const auto at = static_cast<std::size_t>(row) * static_cast<std::size_t>(all.width) + static_cast<std::size_t>(column);
                    if (all.pixels[at] != before.pixels[at]) right = std::max(right, column), bottom = row;
                }
            if (right == 0) return;
            table.person.points(own(), right / scale() - 16 - 20, bottom / scale() - 16 - 12);
            table.person.presses(own(), opensal::button::left, true), table.person.presses(own(), opensal::button::left, false);
            pressed = true;
        });
    }
};
static_assert(opendesk::conformance::Harness<Held>);

}  // namespace

UTest Agent__ItIsADesktopAsOpendeskHasIt{"Agent.ItIsADesktopAsOpendeskHasIt", tag{"agent"}, [] {
    Held       held;
    const auto report = opendesk::conformance::check(held);
    for (const auto& line : report.failed) expect(false) << line;
    expect(report.unsupported.empty() && report.held > 60) << report.held;
    std::println("      {} held", report.held);
}};
