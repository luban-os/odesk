// odesk.agent: a desktop operated by requests alone, as an agent that knows nothing of it does: found by `subjects` and
// `describe`, read, changed, taken back, asked about; two programs upon it, each a conversation of its own.
import std;
import nlohmann.json;
import mcpplibs.mtest;
import odesk.agent;
import odesk.core;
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
    std::mutex                              mutex;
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
                if (const auto message = to->wait(20ms)) {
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
