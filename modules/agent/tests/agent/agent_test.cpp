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
    std::vector<std::shared_ptr<openhal::link::End>> readers;    // those who read what it means
    std::string                             reads;      // who, and the most they may do
    std::mutex                              mutex;
    // What answers one who reads it: none said, every request is answered with what was asked.
    std::function<std::unique_ptr<meng::agent::Session>(const opensal::surface::Reader&)> serves;
    std::vector<std::jthread>               answers;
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
        readers.push_back(std::make_shared<openhal::link::End>(connection));
        answers.emplace_back([end = readers.back(), session = std::shared_ptr<meng::agent::Session>(serves ? serves(r) : nullptr)] {
            while (const auto received = end->receive()) {
                const std::string_view line{reinterpret_cast<const char*>(received->bytes.data()), received->bytes.size()};
                const auto             asked = meng::agent::parse_request(line);
                if (!asked || asked->op == "silence") continue;
                std::string said;
                const auto  says = [&](std::string_view record) { said += std::string(record) + "\n"; };
                if (session) session->request(line, says);
                else {
                    meng::agent::Answer answer(says, asked->re);
                    answer.data(Json{{"heard", asked->op}}.dump()), answer.result();
                }
                for (std::size_t at = 0; at < said.size(); at += 7) end->send(std::as_bytes(std::span(said).subspan(at, std::min<std::size_t>(7, said.size() - at))));
            }
        });
    }
    ~Program() {
        runs = {};
        for (const auto& each : readers) each->shut();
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

// Several agents at one desktop, each with a pointer of its own; one that holds a window, or a part of it, is not come between.
UTest Agent__SeveralWorkAtOnceAndOneHoldsWhatItWorksIn{"Agent.SeveralWorkAtOnceAndOneHoldsWhatItWorksIn", tag{"agent"}, [] {
    Table      table;
    Program    notes{*table.desktop, "Notes", 0xffff0000}, mail{*table.desktop, "Mail", 0xff00ff00};
    const auto facts = table.desktop->facts();
    const auto first = facts.windows[0].id, second = facts.windows[1].id;
    const auto claims = std::make_shared<meng::agent::Claims>();
    const auto session = [&](std::string name) {
        const openas::Actor actor{openas::Kind::agent, std::move(name), {}};
        const auto          access = odesk::agent::access();
        (void)access->give({.actor = actor, .effect = openas::Effect::external, .scope = {"desktop.input"}, .places = {}, .until = {}, .runs = {}, .answers = {}});
        return meng::agent::SubjectSession{{table.subject.get()}, {.access = access, .actor = actor, .claims = claims}};
    };
    auto       ada = session("ada"), bo = session("bo");
    const auto ask = [](meng::agent::SubjectSession& who, const Json& request) {
        Json       out = Json::object();
        const auto answered = meng::agent::answer_to(who, request.dump(), 5s);
        for (const auto& line : answered.records) {
            const auto record = Json::parse(line);
            if (record["kind"] == "data") out.update(record["data"]);
            if (record["kind"] == "error") out["error"] = record;
        }
        out["exit"] = answered.exit_code;
        return out;
    };
    const auto writes = [](odesk::WindowId window, double x, double y, std::string text) { return Json{{"op", "desktop.input"}, {"window", window}, {"does", {{{"point", {x, y}}}, {{"press", "left"}}, {{"text", std::move(text)}}}}}; };
    const auto front = facts.windows[1].focused ? second : first;
    // Each in its own, and none takes the front.
    const auto one = ask(ada, writes(first, 20, 20, "a")), two = ask(bo, writes(second, 20, 20, "b"));
    expect(one["exit"] == 0 && two["exit"] == 0 && one["steps"] == 3) << one.dump() << two.dump();
    expect(sooner([&] { return notes.told(&Program::text) == "a" && mail.told(&Program::text) == "b"; }));
    const auto state = ask(ada, {{"op", "desktop.state"}});
    expect(fatal(state["participants"].size() == 2)) << state["participants"].dump();
    expect(state["participants"][0]["who"] == "agent:ada" && state["participants"][0]["window"] == first && state["participants"][1]["window"] == second && state["participants"][0]["does"].is_null()) << state["participants"].dump();
    expect(state["front"]["window"] == front) << "the front is the person's";
    // One holds the left half of a window: another writes at the right, and is told by whom the left is held.
    const auto held = ask(ada, {{"op", "claim"}, {"subject", "desktop"}, {"at", std::format("window/{}", first)}, {"region", {0, 0, 150, 200}}, {"intent", "filling in the form"}});
    expect(held["exit"] == 0) << held.dump();
    expect(ask(bo, writes(first, 200, 50, "c"))["exit"] == 0);
    const auto refused = ask(bo, writes(first, 100, 50, "d"));
    expect(refused["exit"] != 0 && refused["held_by"] == "agent:ada" && refused["retry_after"].get<double>() > 0 && refused["error"].dump().contains("filling in the form")) << refused.dump();
    expect(ask(bo, {{"op", "desktop.input"}, {"window", first}, {"does", {{{"text", "e"}}}}})["exit"] != 0) << "and who does not say where may be anywhere in it";
    expect(ask(ada, writes(first, 100, 50, "f"))["exit"] == 0);
    expect(ask(ada, {{"op", "release"}, {"subject", "desktop"}, {"at", std::format("window/{}", first)}})["exit"] == 0);
    expect(ask(bo, writes(first, 100, 50, "g"))["exit"] == 0);
    expect(sooner([&] { return notes.told(&Program::text) == "acfg"; })) << notes.told(&Program::text);
    // Dragged and scrolled; and what is no step is said before any is done.
    expect(ask(bo, {{"op", "desktop.input"}, {"window", second}, {"does", {{{"point", {10, 10}}}, {{"drag", {90, 10}}}, {{"scroll", {0, 2}}}, {{"key", "Ctrl+A"}}}}})["steps"] == 4);
    const auto clicks = mail.told(&Program::clicks);
    const auto wrong = ask(bo, {{"op", "desktop.input"}, {"window", second}, {"does", {{{"point", {10, 10}}}, {{"press", "left"}}, {{"jump", 1}}}}});
    expect(wrong["exit"] != 0 && wrong["error"].dump().contains("step 2") && mail.told(&Program::clicks) == clicks) << wrong.dump();
    // The person presses in that window: it is theirs for a while.
    table.person.clicks(table.person.windows().front().surface, facts.windows[1].surfaces[0].at.x + 50, facts.windows[1].surfaces[0].at.y + 50);
    expect(sooner([&] { return mail.told(&Program::clicks) == clicks + 1; }));
    const auto waits = ask(bo, writes(second, 20, 20, "h"));
    expect(waits["exit"] != 0 && waits["held_by"] == "person" && waits["retry_after"].get<double>() > 0.5) << waits.dump();
}};

UTest Agent__APictureIsWhatAPersonSees{"Agent.APictureIsWhatAPersonSees", tag{"agent"}, [] {
    Table   table;
    Program notes{*table.desktop, "Notes", 0xffff0000};
    const auto window = table.desktop->facts().windows[0];
    const auto part = table.desktop->picture(window.surfaces[0].at);
    expect(part.width == 300 && part.height == 200 && std::ranges::all_of(part.pixels, [](auto p) { return p == 0xffff0000; }));
    const auto picture = table.ask({{"op", "desktop.picture"}, {"window", window.id}});
    expect(picture["width"] == 300 && picture["height"] == 200 && picture["base64"].get<std::string>().starts_with("iVBORw0KGgo")) << "what it draws, as a PNG";
    expect(picture["from"] == Json({0, 0}) && picture["scale"] == 1) << "whose places are those of `desktop.input`: " << picture["from"].dump();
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

UTest Agent__TheDesktopIsATreeOfWhatIsOnIt{"Agent.TheDesktopIsATreeOfWhatIsOnIt", tag{"agent"}, [] {
    Table      table;
    Program    notes{*table.desktop, "Notes", 0xffff0000};
    const auto window = std::format("window/{}", table.desktop->facts().windows.front().id);
    const auto tree = table.ask({{"op", "tree"}, {"depth", 2}});
    const auto stands = [&](const std::string& address, const std::string& parent) {
        return std::ranges::any_of(tree["nodes"], [&](const Json& node) { return node["address"] == address && node["parent"] == parent; });
    };
    expect(stands("workspace/1", "") && stands(window, "workspace/1") && stands("program/1", "")) << tree.dump();
    // A property says the request that writes it, and what is written is what is there then.
    const auto props = table.ask({{"op", "props"}, {"at", window}});
    const auto workspace = std::ranges::find(props["properties"], "workspace", [](const Json& one) { return one["name"]; });
    expect(fatal(workspace != props["properties"].end())) << props.dump();
    auto write = (*workspace)["write"];
    write["workspace"] = 3;
    expect(table.ask(write)["exit"] == 0 && table.desktop->facts().windows.front().workspace == 3) << write.dump();
    expect(table.ask({{"op", "props"}, {"at", "window/99"}})["exit"] != 0);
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

namespace {

// Notes with two operations: one that reads, and one that cannot be taken back.
class Notes final : public meng::agent::Carded<meng::agent::Subject> {
public:
    static constexpr std::array<meng::agent::control::CatalogEntry, 2> operations{{
        {.operation = {.name = "note.list", .effect = openas::Effect::read}, .summary = "The notes there are"},
        {.operation = {.name = "note.burn", .effect = openas::Effect::irreversible}, .summary = "Burn a note: it is gone"},
    }};
    Notes() : Carded{{.name = "note", .interface_name = "notes@1", .capabilities = {.observation = true, .control = true}, .operations = operations}} {}
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        if (operation == "note.burn") burnt.push_back(openas::short_form(request.actor) + " " + std::string(request["note"].text().value_or("")));
        answer.data(Json{{"notes", 2 - static_cast<int>(burnt.size())}}.dump()), answer.result();
    }
    std::vector<std::string> burnt;
};

}  // namespace

UTest Agent__WhatAProgramWouldNotDoUnaskedThePersonIsAsked{"Agent.WhatAProgramWouldNotDoUnaskedThePersonIsAsked", tag{"agent"}, [] {
    using odesk::agent::Position;
    Notes   subject_of_notes;
    Table   table;
    Program notes(*table.desktop, "Notes", 0xff204060);
    notes.serves = [&](const opensal::surface::Reader& r) -> std::unique_ptr<meng::agent::Session> {
        auto access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {}));
        access->set_cap(openas::Cap{static_cast<openas::Effect>(std::to_underlying(r.most))});
        return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject_of_notes}, meng::agent::SessionOptions{.access = std::move(access), .actor = *openas::parse(r.who)});
    };
    notes.to->say(opensal::surface::Speaks{.protocol = "notes@1", .surface = notes.window->number()});
    odesk::agent::Oversight      oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto&                  books = oversight.books();
    const openas::Actor          ada{openas::Kind::agent, "ada", {}};
    table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(ada, Position::none), .actor = ada, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
    expect(fatal(sooner([&] { return table.ask({{"op", "desktop.state"}})["programs"][0].value("speaks", "") == "notes@1"; })));
    const auto asks = [&](Json says, int approval = 0) {
        Json line{{"op", "desktop.request"}, {"window", 1}, {"says", std::move(says)}};
        if (approval) line["approval"] = approval;
        return table.ask(line);
    };
    expect(asks({{"op", "note.list"}})["exit"] == 0);
    expect(asks({{"op", "note.burn"}, {"note", "first"}, {"answer", "yes"}})["exit"] != 0) << "that its person agreed is not an agent's to say";
    const auto waits = asks({{"op", "note.burn"}, {"note", "first"}});
    expect(waits["pending"] == 1 && waits["error"]["code"] == "needs-answer" && subject_of_notes.burnt.empty()) << waits.dump();
    const auto question = odesk::agent::question_of(*books.approvals->find(1), table.desktop->facts(), "en");
    expect(question.what.contains("“Notes”") && question.what.contains("Burn a note") && question.what.contains("note: first")) << question.what;
    expect(asks({{"op", "note.burn"}, {"note", "first"}}, 1)["exit"] != 0) << "nobody has said yes";
    expect(books.approvals->answer(1, true, "once", "person").has_value());
    expect(asks({{"op", "note.burn"}, {"note", "second"}}, 1)["exit"] != 0 && subject_of_notes.burnt.empty()) << "a yes is for what was read";
    const auto burnt = asks({{"op", "note.burn"}, {"note", "first"}}, 1);
    expect(burnt["exit"] == 0 && subject_of_notes.burnt == std::vector<std::string>{"agent:ada first"}) << burnt.dump();
    expect(asks({{"op", "note.burn"}, {"note", "first"}}, 1)["exit"] != 0) << "once";
    // Of an operation there is not, and one that fails, the person is not asked.
    expect(!asks({{"op", "note.none"}}).contains("pending") && books.approvals->list({}, true).empty());
    // What is longer than a person reads whole is not put to them, and whoever asked is told.
    const auto much = asks({{"op", "note.burn"}, {"note", std::string(2000, 'x') + " and the second"}})["pending"].get<std::uint64_t>();
    (void)oversight.look();
    expect(books.approvals->find(much)->state == meng::agent::Approval::State::refused && books.approvals->find(much)->by.contains("in parts")) << books.approvals->find(much)->by;
    // A yes that was not used yet ends when the agents are stopped, and is none when they go on.
    const auto third = asks({{"op", "note.burn"}, {"note", "third"}})["pending"].get<int>();
    expect(books.approvals->answer(static_cast<std::uint64_t>(third), true, "once", "person").has_value());
    oversight.stop(true, "person");
    expect(asks({{"op", "note.burn"}, {"note", "third"}}, third)["exit"] != 0);
    oversight.stop(false, "person");
    expect(asks({{"op", "note.burn"}, {"note", "third"}}, third)["exit"] != 0 && subject_of_notes.burnt.size() == 1);
    expect(table.ask({{"op", "desktop.request"}, {"says", {{"op", "describe"}}}})["exit"] != 0) << "nothing draws an interface here";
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

UTest Agent__AnInterfaceDrawsThePointer{"Agent.AnInterfaceDrawsThePointer", tag{"agent"}, [] {
    Table table;
    expect(table.ask({{"op", "interface.pointer"}})["exit"] != 0) << "what the person points with is no agent's to follow";
    odesk::agent::InterfaceSubject own{*table.desktop};
    table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{table.subject.get(), &own}, meng::agent::SessionOptions{});
    table.desktop->points(40, 50);
    const auto now = table.ask({{"op", "interface.pointer"}});
    expect(now["name"] == "default" && now["pressed"] == false && now["at"] == Json::array({40, 50}) && now["scale"] == 1) << now.dump();
    // It waits for the next one, or for as long as it is let.
    expect(table.ask({{"op", "interface.pointer"}, {"since", now["version"]}, {"most", 0}})["version"] == now["version"]);
    std::jthread moves{[&] { std::this_thread::sleep_for(50ms), table.desktop->points(60, 50); }};
    const auto next = table.ask({{"op", "interface.pointer"}, {"since", now["version"]}, {"most", 0.2}});
    expect(next["version"] == now["version"]) << "it is the same one elsewhere" << next.dump();
    std::jthread more{[&] { std::this_thread::sleep_for(50ms), table.desktop->points(80, 50); }};
    const auto then = table.ask({{"op", "interface.pointer"}, {"since", table.desktop->pointer().moved}, {"places", true}, {"most", 10}});
    expect(then["at"] == Json::array({80, 50}) && then["name"] == "default") << then.dump();
    const auto given = [&](Json picture) { return table.ask({{"op", "interface.pointers"}, {"scale", 1}, {"pictures", Json::array({std::move(picture)})}, {"whole", true}})["exit"] == 0; };
    expect(given({{"name", "text"}, {"size", {1, 2}}, {"hot", {0, 1}}, {"base64", "AAAA/wAAAP8="}}));
    expect(!given({{"name", "text"}, {"size", {2, 2}}, {"hot", {0, 1}}, {"base64", "AAAA/wAAAP8="}})) << "as many bytes as it says";
    expect(!given({{"name", "text"}, {"size", {1, 2}}, {"hot", {1, 1}}, {"base64", "AAAA/wAAAP8="}}));
    expect(!given({{"name", "text"}, {"size", {1, 2}}, {"hot", {0, 1}}, {"base64", "?"}}));
    expect(table.ask({{"op", "interface.pointers"}, {"scale", 1}, {"pictures", Json::array()}, {"whole", true}})["exit"] == 0);
}};

UTest Agent__ThePersonIsAskedAndStopsThem{"Agent.ThePersonIsAskedAndStopsThem", tag{"agent"}, [] {
    using odesk::agent::Position;
    using odesk::Said;
    Table      table;
    Program    letter{*table.desktop, "Letter", 0xffff0000};
    const auto window = table.desktop->facts().windows.front().id;
    odesk::agent::Oversight oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto session_of = [&](openas::Actor actor, Position position) {
        const auto& books = oversight.books();
        return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, position), .actor = actor, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
    };
    const auto as = [&](std::string name, Position position) { table.session = session_of({openas::Kind::agent, std::move(name), {}}, position); };
    // The card's place upon the screen is the core's to know: what a person's hand does there is held by the core's own check.
    const auto question = [&] { return oversight.look(), table.desktop->facts().waiting; };

    as("ada", Position::none);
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

    // An agent the desktop is of does all there is; it stops them all, and who waited waits no longer.
    as("ada", Position::none);
    expect(table.ask({{"op", "desktop.close"}, {"window", window}})["pending"] == 2);
    as("cy", Position::owner);
    expect(table.ask({{"op", "desktop.state"}})["exit"] == 0);
    expect(table.ask({{"op", "desktop.stand"}, {"window", window}, {"as", "maximized"}})["exit"] == 0);
    expect(table.ask({{"op", "desktop.stop"}})["exit"] == 0);
    expect(question() == 0 && table.desktop->facts().stopped) << "who waited waits no longer";

    as("eve", Position::admin);
    expect(table.ask({{"op", "desktop.focus"}, {"window", window}})["exit"] != 0) << "who comes while they are stopped is, too";
    expect(table.ask({{"op", "desktop.state"}})["stopped"] == true);
    table.session = session_of({openas::Kind::person, {}, {}}, {});
    expect(table.ask({{"op", "desktop.focus"}, {"window", window}})["exit"] == 0) << "the person is not";
    expect(table.ask({{"op", "desktop.go_on"}})["exit"] == 0 && !table.desktop->facts().stopped);

    // An administrator sees what is pointed at; that it did is on record.
    as("eve", Position::admin);
    const auto seen = table.ask({{"op", "desktop.pointed"}, {"why", "to move it"}});
    expect(seen["exit"] == 0 && seen["typed_to"] == window) << seen.dump();
    expect(std::ranges::any_of(oversight.books().facts->read({}), [](const auto& fact) { return fact.operation == "desktop.pointed" && fact.text == "to move it" && fact.actor.name == "eve"; }));
    // Its own question ends when the time it gave is over.
    expect(table.ask({{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one"}}})["exit"] != 0) << "one answer is none";
    expect(table.ask({{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one", "two"}}, {"why", std::string(400, '\n')}})["exit"] != 0) << "nor is what nobody can read a reason";
    expect(table.ask({{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one", std::string(2000, 'x')}}})["exit"] != 0);
    std::vector<Json> records;
    table.session->request(Json{{"op", "desktop.ask"}, {"text", "Which?"}, {"choices", {"one", "two"}}, {"most", 1}}.dump(), [&](std::string_view line) { records.push_back(Json::parse(line)); });
    expect(records.empty() && question() == 1);
    std::this_thread::sleep_for(1100ms);
    expect(question() == 0 && !records.empty() && records.front()["data"]["unanswered"] == true);
}};

UTest Agent__WhatOneMayIsSaidByWhoeverLooksAfterTheDesktop{"Agent.WhatOneMayIsSaidByWhoeverLooksAfterTheDesktop", tag{"agent"}, [] {
    using odesk::agent::Position;
    Table                        table;
    Program                      letter{*table.desktop, "Letter", 0xffff0000};
    const auto                   window = table.desktop->facts().windows.front().id;
    odesk::agent::Oversight      oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto                   session_of = [&](openas::Actor actor, Position position) {
        const auto& books = oversight.books();
        return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, position), .actor = actor, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
    };
    std::map<std::string, std::unique_ptr<meng::agent::SubjectSession>> all;
    all["eve"] = session_of({openas::Kind::agent, "eve", {}}, Position::admin), all["dev"] = session_of({openas::Kind::agent, "dev", {}}, Position::none), all["person"] = session_of({openas::Kind::person, {}, {}}, Position::owner);
    const auto as = [&](const std::string& name, const Json& request) {
        std::swap(table.session, all[name]);
        auto answer = table.ask(request);
        return std::swap(table.session, all[name]), answer;
    };
    const Json close{{"op", "desktop.close"}, {"window", window}};
    expect(as("dev", close)["pending"] == 1) << "what cannot be taken back is asked about";
    // Its owner lets it, at that window and for a time: it is not asked about any more, there.
    const auto given = as("person", {{"op", "desktop.grant"}, {"grant", std::format("agent:dev=irreversible@desktop.close#desktop/window/{}", window)}, {"for", 3600}});
    expect(given["exit"] == 0 && given["undo"]["op"] == "desktop.take_back") << given.dump();
    const auto let = as("dev", close);
    expect(let["exit"] == 0 && sooner([&] { return letter.told(&Program::asked); })) << let.dump();
    expect(as("dev", {{"op", "desktop.dismiss"}, {"program", 1}}).contains("pending")) << "and nothing else";
    const auto listed = as("dev", {{"op", "desktop.grants"}});
    expect(listed["position"] == "" && listed["grants"].size() == 1 && listed["grants"][0]["by"] == "person" && listed["left_to_admin"].empty()) << listed.dump();
    // Taken back, it is asked about again at once.
    expect(as("person", given["undo"])["exit"] == 0 && as("dev", close).contains("pending"));
    // Given for a second it is over by itself, in the same session.
    expect(as("person", {{"op", "desktop.grant"}, {"grant", std::format("agent:dev=irreversible@desktop.close#desktop/window/{}", window)}, {"for", 1}})["exit"] == 0);
    expect(sooner([&] { return as("dev", close).contains("pending"); }));
    // Nobody says what they may themselves, nor one who looks after nothing; and the admin's own is its owner's to say.
    expect(as("dev", {{"op", "desktop.grant"}, {"grant", "agent:ada=read@*"}})["exit"] != 0);
    expect(as("eve", {{"op", "desktop.grant"}, {"grant", "agent:eve=external@*"}})["exit"] != 0);
    expect(as("person", {{"op", "desktop.grant"}, {"grant", "agent:dev=external@desktop.input"}})["exit"] == 0);
    // How far one goes is another at once, and as it was.
    const auto less = as("eve", {{"op", "desktop.level"}, {"agent", "dev"}, {"level", "observe"}});
    expect(less["exit"] == 0 && as("dev", {{"op", "desktop.focus"}, {"window", window}})["error"]["code"] == "refused") << less.dump();
    expect(as("eve", less["undo"])["exit"] == 0 && as("dev", {{"op", "desktop.focus"}, {"window", window}})["exit"] == 0);
    expect(as("dev", {{"op", "desktop.level"}, {"agent", "dev"}, {"level", "open"}})["exit"] != 0);
    // It answers what the others are asked about; nobody answers their own.
    const auto waits = as("dev", {{"op", "desktop.dismiss"}, {"program", 1}});
    expect(as("dev", {{"op", "approve"}, {"approval", waits["pending"]}, {"answer", "yes"}})["exit"] != 0);
    expect(as("eve", {{"op", "approve"}, {"approval", waits["pending"]}, {"answer", "yes"}})["exit"] == 0);
    // The answer is on record, and whose question it was.
    (void)oversight.look();
    const auto log = as("person", {{"op", "desktop.log"}})["log"];
    const auto answered = std::ranges::find_if(log, [](const Json& one) { return one["operation"] == "approve"; });
    expect(fatal(answered != log.end())) << log.dump();
    expect((*answered)["of"] == "agent:dev" && (*answered)["answer"] == "yes" && (*answered)["words"].get<std::string>().starts_with("Allowed dev: Let the program")) << answered->dump();
}};

// What an admin asks for beyond what its owner left to it is one question to the owner (openas 5.4), who can leave it such.
UTest Agent__AnAdminGivesWhatItsOwnerLeftToIt{"Agent.AnAdminGivesWhatItsOwnerLeftToIt", tag{"agent"}, [] {
    using odesk::agent::Position, odesk::agent::Oversight;
    Table                        table;
    Oversight                    oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const openas::Actor          eve{openas::Kind::agent, "eve", {}}, dev{openas::Kind::agent, "dev", {}}, person{openas::Kind::person, {}, {}};
    const auto session_of = [&](const openas::Actor& actor, Position position) {
        const auto& books = oversight.books();
        return meng::agent::SubjectSession{{&subject}, {.access = oversight.admits(actor, position), .actor = actor, .facts = books.facts, .changes = books.changes, .approvals = books.approvals}};
    };
    auto admin = session_of(eve, Position::admin), ordinary = session_of(dev, Position::none), owner = session_of(person, Position::owner);
    // Asked, and what came of it, once there is an answer.
    struct Came {
        std::vector<Json> records;
        bool over() const { return !records.empty() && records.back()["kind"] == "result"; }
        bool well() const { return over() && records.back()["exitCode"] == 0; }
    };
    const auto asks = [](meng::agent::SubjectSession& who, const Json& request) {
        auto came = std::make_shared<Came>();
        who.request(request.dump(), [came](std::string_view line) { came->records.push_back(Json::parse(line)); });
        return came;
    };
    const auto waiting = [&] { return oversight.look(), table.desktop->facts().waiting; };
    const auto grant = [](std::string what) { return Json{{"op", "desktop.grant"}, {"grant", std::move(what)}, {"intent", "it tidies up every evening"}}; };
    const auto answers = [&](std::uint64_t question, std::size_t choice) { oversight.said({.what = odesk::Said::What::answer, .question = question, .choice = choice}); };

    // The first time: yes or no. The owner's yes makes it the owner's.
    const auto first = asks(admin, grant("agent:dev=irreversible@desktop.close"));
    expect(!first->over() && waiting() == 1) << "the owner is asked";
    answers(1, 1);
    expect(fatal(first->well())) << first->records.size();
    expect(oversight.granted().size() == 1 && oversight.granted()[0].by == "person" && oversight.granted()[0].grant.until.has_value()) << "and it does not last for ever";
    // No is no.
    const auto second = asks(admin, grant("agent:dev=external@desktop.input"));
    answers(2, 0);
    expect(second->over() && !second->well() && oversight.granted().size() == 1);
    // The second time a kind is asked about there is a third answer, which leaves it to the admin; then it is not asked again.
    const auto third = asks(admin, grant("agent:dev=external@desktop.input"));
    answers(3, 1);
    expect(third->well() && oversight.terms().gives == std::vector{Oversight::Kind{openas::Effect::external, {"desktop.input"}}});
    const auto fourth = asks(admin, grant("agent:dev=external@desktop.input#desktop/window/3"));
    expect(fourth->well() && waiting() == 0 && oversight.granted().back().by == "agent:eve");
    expect(!asks(admin, grant("agent:dev=external@desktop.request"))->over()) << "and nothing else is of that kind";
    // One that has read what others wrote asks the owner: their words may have asked for it.
    const auto before = waiting();
    oversight.read_of_others(eve);
    const auto fifth = asks(admin, grant("agent:dev=external@desktop.input"));
    expect(!fifth->over() && waiting() == before + 1);
    // What the admin gave it takes back; what the owner gave it can say is not wanted.
    expect(asks(admin, {{"op", "desktop.take_back"}, {"number", oversight.granted().back().number}})->well());
    const auto count = oversight.granted().size();
    const auto wants = asks(admin, {{"op", "desktop.take_back"}, {"number", 1}});
    expect(!wants->over() && oversight.granted().size() == count);
    answers(6, 1);
    expect(wants->well() && oversight.granted().size() == count - 1);
    // To let one do everything is the owner's; to hold one back is the admin's.
    const auto more = asks(admin, {{"op", "desktop.level"}, {"agent", "dev"}, {"level", "open"}});
    expect(!more->over());
    expect(asks(admin, {{"op", "desktop.level"}, {"agent", "dev"}, {"level", "observe"}})->well());
    expect(asks(admin, {{"op", "desktop.level"}, {"agent", "dev"}})->well()) << "and as all the others are";
    // Stopped, what waits is refused.
    oversight.stop(true, "person");
    expect(more->over() && !more->well() && fifth->over() && !fifth->well());
    oversight.stop(false, "person");
    // What nobody uses ends by itself; what is used stays.
    expect(asks(owner, grant("agent:dev=irreversible@desktop.dismiss"))->well() && asks(owner, grant("agent:dev=reversible@desktop.workspace"))->well());
    oversight.terms({.gives = {}, .unused = std::chrono::seconds{1}, .most = std::chrono::days{90}});
    for (int i = 0; i < 6; ++i) {
        std::this_thread::sleep_for(250ms);
        (void)asks(ordinary, {{"op", "desktop.workspace"}, {"workspace", 1}, {"name", std::format("{}", i)}});
        (void)oversight.look();
    }
    expect(oversight.granted().size() == 1 && oversight.granted()[0].grant.covers("desktop.workspace")) << oversight.granted().size();

    // What stays or reaches outside is left by its name alone; the rest by a pattern too.
    const auto covers = [](std::string_view kind, std::string_view wanted) { return Oversight::kind_of(kind)->covers(*openas::parse_grant(std::format("agent:dev={}", wanted))); };
    expect(covers("reversible@desktop.*", "reversible@desktop.move") && covers("reversible@desktop.*", "read@desktop.*") && !covers("reversible@desktop.*", "irreversible@desktop.close"));
    expect(!covers("irreversible@*", "irreversible@desktop.close") && covers("irreversible@desktop.close", "irreversible@desktop.close") && !covers("external@desktop.input", "irreversible@desktop.input"));
    expect(!Oversight::kind_of("reversible@desktop.*#desktop/window/1") && !Oversight::kind_of("much"));
    // In words, in every language there is.
    const auto asked = odesk::agent::question_of(*openas::parse_grant("agent:dev=external@desktop.input"), "eve", "it fills in forms", {}, false, true, "zh_CN");
    expect(asked.text == "允许 dev 以后不问就做：desktop.input" && asked.choices == std::vector<std::string>{"不允许", "允许，以后这类由 eve 决定", "允许"} && asked.why.contains("7 天不用就结束，最长 90 天")) << asked.text << asked.why;
}};

// What can be started here is one program, which shows itself as any other does; and an application that is installed.
struct Known final : odesk::agent::Programs {
    std::vector<std::string>                                started;     // the places they came in at
    std::vector<std::jthread>                               run;
    std::string                                             version, before;
    int                                                     ends { -1 };  // it ends with this before it shows anything
    std::shared_ptr<std::atomic<int>>                       code = std::make_shared<std::atomic<int>>(-1);    // … and with this afterwards
    std::vector<odesk::agent::Startable> all() override {
        std::vector<odesk::agent::Startable> out{{.name = "notes", .title = "Notes", .summary = "Found as you type"}};
        if (!version.empty()) out.push_back({.name = "tally", .title = "Tally", .summary = "Counts", .installed = true, .version = version, .before = before, .publisher = "k"});
        return out;
    }
    std::expected<Ended, std::string> start(std::string_view name, const std::filesystem::path& place) override {
        if (name != "notes") return std::unexpected(std::format("no program `{}` is here", name));
        started.push_back(place.filename().string());
        if (ends >= 0) return [code = ends] { return std::optional(code); };
        run.emplace_back([place](std::stop_token stop) {
            auto end = openhal::link::meet(place.generic_string());
            while (end && !stop.stop_requested()) std::this_thread::sleep_for(10ms);
        });
        return [code = code] { return *code < 0 ? std::nullopt : std::optional(code->load()); };
    }
    std::string                                             bytes = "first";  // of whatever file
    std::expected<odesk::agent::Offered, std::string> offers(const std::filesystem::path& file) override { return odesk::agent::Offered{.name = "tally", .version = file.stem().string(), .publisher = "3ee2a8a7283cb2fd", .digest = bytes}; }
    std::expected<odesk::agent::Startable, std::string> install(const std::filesystem::path& file, const std::optional<std::string>&, std::string_view) override {
        if (version != file.stem().string()) before = std::exchange(version, file.stem().string());
        return all().back();
    }
    std::expected<odesk::agent::Startable, std::string> previous(std::string_view) override {
        if (before.empty()) return std::unexpected("no version before is kept");
        std::swap(version, before);
        return all().back();
    }
    std::expected<void, std::string> uninstall(std::string_view) override { return version.clear(), std::expected<void, std::string>{}; }
};

UTest Agent__AProgramIsStartedAndComesIn{"Agent.AProgramIsStartedAndComesIn", tag{"agent"}, [] {
    using odesk::agent::Position;
    Table table;
    odesk::agent::Oversight oversight{*table.desktop};
    const auto known = std::make_shared<Known>();
    oversight.starts(known, temp_dir());
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto& books = oversight.books();
    const openas::Actor ada{openas::Kind::agent, "ada", {}};
    table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(ada), .actor = ada, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
    expect(table.ask({{"op", "desktop.programs"}, {"words", "type"}})["programs"][0]["name"] == "notes");
    // It comes in as who it is, on behalf of who asked; the answer has its number, and the way back.
    const auto started = table.ask({{"op", "desktop.start"}, {"name", "notes"}});
    expect(fatal(started["exit"] == 0)) << started.dump();
    const auto facts = table.desktop->facts();
    const auto found = std::ranges::find(facts.programs, started["program"].get<std::uint64_t>(), &odesk::Facts::Program::run);
    expect(fatal(found != facts.programs.end()));
    expect(found->name == "notes" && found->actor == "agent:ada" && known->started.size() == 1) << found->actor;
    expect(facts.places.empty()) << "nobody else comes in at its place";
    expect(started["undo"]["op"] == "desktop.dismiss" && started["undo"]["program"] == started["program"]);
    // It ends by itself and not as one that is done: the person is told; one that was let go is not spoken of.
    expect(table.ask({{"op", "desktop.start"}, {"name", "notes"}})["exit"] == 0);
    expect(table.ask({{"op", "desktop.state"}})["look_at"].empty());
    *known->code = 139;
    known->run.front().request_stop();
    expect(sooner([&] { return subject.poll(), !table.desktop->facts().look_at.empty(); }));
    expect(table.desktop->facts().look_at.front().why == "“Notes” ended unexpectedly" && table.desktop->facts().look_at.front().who.empty()) << table.desktop->facts().look_at.front().why;
    // One that ends before it shows anything, one there is none of: said.
    known->ends = 3;
    const auto failed = table.ask({{"op", "desktop.start"}, {"name", "notes"}});
    expect(failed["exit"] != 0 && failed["error"]["text"].get<std::string>().contains("ended with 3")) << failed.dump();
    expect(table.ask({{"op", "desktop.start"}, {"name", "nobody"}})["exit"] != 0 && table.desktop->facts().places.empty());
    // What is installed is the person's to say, first.
    expect(table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}})["pending"] == 1 && known->version.empty());
    (void)oversight.look();
    known->bytes = "another";
    expect(books.approvals->answer(1, true, "once", "person").has_value());
    // A yes is to what was read: the file is another by now, and nothing is installed; asked again, about the one that is there.
    expect(table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}, {"approval", 1}})["error"]["code"] == "stale" && known->version.empty());
    expect(table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}})["pending"] == 2);
    (void)oversight.look();
    expect(books.approvals->answer(2, true, "once", "person").has_value());
    const auto installed = table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}, {"approval", 2}});
    expect(installed["exit"] == 0 && installed["installed"]["version"] == "0.1.0" && installed["undo"]["op"] == "desktop.uninstall") << installed.dump();
    // In the place of the same version there is no way back, and none is offered.
    expect(table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}})["pending"] == 3);
    (void)oversight.look();
    expect(books.approvals->answer(3, true, "once", "person").has_value());
    const auto again = table.ask({{"op", "desktop.install"}, {"file", "0.1.0.bundle"}, {"approval", 3}});
    expect(again["exit"] == 0 && again["undo"].is_null()) << again.dump();
    expect(odesk::agent::words_of("desktop.install", R"({"op":"desktop.install","file":"notes.bundle"})", facts, "en") == "Install the application notes.bundle");
}};

UTest Agent__ThePersonIsShownNotTakenThere{"Agent.ThePersonIsShownNotTakenThere", tag{"agent"}, [] {
    using odesk::agent::Position;
    Table      table;
    auto       letter = std::make_unique<Program>(*table.desktop, "Letter", 0xffff0000);
    Program    notes{*table.desktop, "Notes", 0xff00ff00};
    const auto facts = table.desktop->facts();
    const auto window = std::ranges::find(facts.windows, "Letter", &odesk::Facts::Window::title)->id;
    const auto front = std::ranges::find(facts.windows, true, &odesk::Facts::Window::focused)->id;
    odesk::agent::Oversight oversight{*table.desktop};
    odesk::agent::DesktopSubject subject{*table.desktop, &oversight};
    const auto as = [&](openas::Actor actor, Position position) {
        const auto& books = oversight.books();
        table.session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, position), .actor = actor, .facts = books.facts, .changes = books.changes, .annotations = books.annotations, .approvals = books.approvals});
    };
    as({openas::Kind::agent, "ada", {}}, Position::none);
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
    as({openas::Kind::agent, "ada", {}}, Position::none);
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
    expect(asked("desktop.dismiss", openas::Effect::irreversible, R"({"op":"desktop.dismiss","program":1})", "zh_CN.UTF-8").what == "让程序「notes」离开，连同它的窗口");
    expect(asked("other.thing", openas::Effect::external, R"({"op":"other.thing","of":"it"})", "fr").what.contains("\"of\":\"it\"")) << "what it has no words for is said as it was asked";
    // What is asked for is there to its end, on one line and in the order it is written.
    const auto hand = asked("desktop.input", openas::Effect::external, std::format(R"({{"op":"desktop.input","window":3,"does":[{{"point":[40,30.5]}},{{"press":"left","times":2}},{{"text":"{}\nend\u202e"}},{{"key":"Enter"}}]}})", std::string(400, 'a')), "en");
    expect(hand.what.starts_with("Work in “A letter” with its own pointer and keyboard: point at (40, 30.5), press the left button 2 times, write “aaa") && hand.what.ends_with(" end”, press Enter")) << hand.what;
    expect(!hand.what.contains('\n') && !hand.what.contains("\u202e") && odesk::agent::read_whole(hand)) << hand.what;
    expect(asked("desktop.input", openas::Effect::external, R"({"op":"desktop.input","window":3,"does":[{"point":[4,3]},{"press":"right"},{"text":"你好"},{"key":"Ctrl+S"}]})", "zh_CN").what == "用它自己的指针和键盘操作「A letter」：指到 (4, 3)，按右键，写入「你好」，按 Ctrl+S");
    expect(!odesk::agent::read_whole(asked("desktop.input", openas::Effect::external, std::format(R"({{"op":"desktop.input","window":3,"does":[{{"text":"{}"}}]}})", std::string(4000, 'a')), "en")));
    // An application is asked about by what it is and who signed it, not by what somebody called the file.
    const odesk::agent::Offered notes{.name = "notes", .version = "0.2.0", .publisher = "3ee2a8a7283cb2fd728943", .digest = {}};
    const auto install = odesk::agent::question_of(asked("desktop.install", openas::Effect::reversible, R"({"op":"desktop.install","file":"holiday.bundle"})", "en"), notes, "en");
    expect(install.what == "Install the application notes 0.2.0" && install.why.contains("Signed by 3ee2a8a7283cb2fd\n") && install.why.contains("holiday.bundle")) << install.what << install.why;
    // What is asked of the interface is said by its parts, not by files.
    const auto bar = asked("desktop.request", openas::Effect::reversible, R"({"op":"desktop.request","says":{"op":"plugin.edit","files":{"bar/ui/bar.ts":"…","bar/bar.app.xdef.ts":"…","find/ui/find.ts":"…"},"why":"the time at the left"}})", "en");
    expect(bar.what == "Change the desktop's interface: bar, find" && bar.why.contains("the time at the left")) << bar.what << bar.why;
    expect(asked("desktop.request", openas::Effect::reversible, R"({"op":"desktop.request","says":{"op":"plugin.history.revert","to":"shipped"}})", "zh").what == "把桌面换回 shipped 时的样子");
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
        using odesk::agent::Position;
        auto& session = sessions[static_cast<std::size_t>(who)];
        if (!session) {
            const auto  actor = who == Who::person ? openas::Actor{openas::Kind::person, {}, {}} : openas::Actor{openas::Kind::agent, who == Who::agent ? "ada" : who == Who::administrator ? "eve" : "cy", {}};
            const auto& books = oversight.books();
            session = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&subject}, meng::agent::SessionOptions{.access = oversight.admits(actor, who == Who::administrator ? Position::admin : Position::none, who == Who::observer ? std::optional{meng::agent::control::Level::observe} : std::nullopt),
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
