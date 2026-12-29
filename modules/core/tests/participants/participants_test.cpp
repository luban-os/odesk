// odesk.core: several work at one desktop at once, each with a pointer and a keyboard of their own: the person by their
// devices, agents by `Desktop::act`. What one does comes to nobody else's window, and the person's hand is never touched.
import std;
import mcpplibs.mtest;
import opensal;
import opensal.keys;
import opensal.surface;
import osal.headless;
import osal.server;
import odesk.core;
import odesk.participant;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace surface = opensal::surface;
namespace link = openhal::link;
namespace is = opensal::is;
namespace button = opensal::button;
namespace mod = opensal::mod;
using odesk::Act;

namespace {

bool sooner(auto is_so) {
    for (int i = 0; i < 2000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

// A desktop in memory, the person before it, and what came of the agents' acts.
struct Room {
    osal::Headless                       person;
    std::unique_ptr<odesk::Desktop>      desktop;
    std::mutex                           mutex;
    std::map<std::uint64_t, odesk::Acted> acted;
    std::jthread                         turns;

    explicit Room(std::chrono::nanoseconds pace = 1ms) {
        odesk::layout::Options layout;
        layout.rule = odesk::layout::Rule::stack;
        auto made = odesk::Desktop::upon(person.stage(), {.layout = layout, .pace = pace});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        desktop = *std::move(made);
        turns = std::jthread{[this](std::stop_token ends) {
            while (!ends.stop_requested() && desktop->turn(100ms)) {
                const std::lock_guard held{mutex};
                for (const auto& one : desktop->acted()) acted[one.number] = one;
            }
        }};
        expect(fatal(sooner([&] { return !person.windows().empty(); })));
    }
    ~Room() {
        turns.request_stop();
        desktop->wake();
        turns.join();
    }
    std::uint32_t own() const { return person.windows().front().surface; }
    std::optional<odesk::Acted> came_of(std::uint64_t number) {
        std::optional<odesk::Acted> out;
        sooner([&] {
            const std::lock_guard held{mutex};
            const auto it = acted.find(number);
            if (it != acted.end()) out = it->second;
            return out.has_value();
        });
        return out;
    }
    odesk::Acted does(Act act) {
        const auto came = came_of(desktop->act(std::move(act)));
        expect(fatal(came.has_value())) << "an act comes to an end";
        return *came;
    }
};

// A program that keeps what it hears, and does what it is told to.
class Program {
public:
    Program(Room& room, std::string name, std::string actor = {}) : room_{room} {
        auto ends = link::End::pair();
        expect(fatal(ends.has_value()));
        run_ = room.desktop->admit(std::move(ends->second), {.name = std::move(name), .actor = std::move(actor)});
        end_ = std::move(ends->first);
        hears_ = std::jthread{[this](std::stop_token stops) {
            link::Inbox inbox{end_};
            while (!stops.stop_requested() && !inbox.over()) {
                const auto received = inbox.wait(50ms);
                if (!received) continue;
                if (auto message = surface::decode(received->bytes)) {
                    const std::lock_guard held{mutex_};
                    std::visit([&](const auto& each) { on(each); }, *message);
                }
            }
        }};
    }
    ~Program() {
        hears_.request_stop();
        hears_.join();
    }
    void says(const surface::Message& message) { end_->send(surface::encode(message)); }
    // A window that wants text, at its place upon the plane; its number there.
    odesk::WindowId opens(std::uint32_t number, const std::string& title, const odesk::layout::Rect& at, bool wants = true) {
        says(surface::Open{.surface = number, .title = title, .width = static_cast<std::uint32_t>(at.width), .height = static_cast<std::uint32_t>(at.height)});
        expect(fatal(sooner([&] { return window(title) != 0; }))) << title;
        if (wants) wants_text(number);
        room_.desktop->place(window(title), at);
        expect(sooner([&] { return facts(title).at == at; }));
        return window(title);
    }
    void wants_text(std::uint32_t number, bool on = true) { says(surface::Typing{.surface = number, .wanted = on, .width = 100, .height = 20}); }
    odesk::Facts::Window facts(const std::string& title) const {
        for (const auto& w : room_.desktop->facts().windows)
            if (w.run == run_ && w.title == title) return w;
        return {};
    }
    odesk::WindowId window(const std::string& title) const { return facts(title).id; }

    // What it heard: words of `presses 1 left`, `text 1 …`, as they came.
    std::vector<std::string> heard() const {
        const std::lock_guard held{mutex_};
        return heard_;
    }
    std::size_t count(std::string_view word) const {
        const std::lock_guard held{mutex_};
        return static_cast<std::size_t>(std::ranges::count_if(heard_, [&](const std::string& each) { return each.starts_with(word); }));
    }
    void forgets() {
        const std::lock_guard held{mutex_};
        heard_.clear();
    }
    std::uint32_t typed_to() const {
        const std::lock_guard held{mutex_};
        return typed_to_;
    }
    surface::Offer offer() const {
        const std::lock_guard held{mutex_};
        return offer_;
    }
    std::uint64_t act() const {
        const std::lock_guard held{mutex_};
        return act_;
    }
    std::uint64_t run() const { return run_; }

private:
    template <class M> void on(const M&) {}
    void on(const surface::State& s) {
        const bool typed = (s.flags & is::typed_to) != 0;
        if (typed && typed_to_ != s.surface) typed_to_ = s.surface, heard_.push_back(std::format("typed_to {}", s.surface));
        else if (!typed && typed_to_ == s.surface) typed_to_ = 0, heard_.push_back(std::format("left {}", s.surface));
    }
    void on(const surface::Pointer& p) {
        if (p.act) act_ = p.act;
        const auto at = std::format("{} {:.0f},{:.0f}", p.surface, opensal::logical(p.x), opensal::logical(p.y));
        if (p.does == surface::Does::presses) heard_.push_back(std::format("presses {}", at)), down_ = true;
        else if (p.does == surface::Does::lets_go) heard_.push_back(std::format("lets_go {}", at)), down_ = false;
        else if (p.does == surface::Does::moves) heard_.push_back(std::format("{} {}", down_ ? "drags" : "moves", at));
    }
    void on(const surface::Key& k) {
        if (k.act) act_ = k.act;
        if (k.press == surface::Press::down) heard_.push_back(std::format("key {} {:x} {}", k.surface, k.symbol, k.modifiers));
    }
    void on(const surface::Wheel& w) { heard_.push_back(std::format("wheel {} {} {}", w.surface, static_cast<std::int32_t>(w.right), static_cast<std::int32_t>(w.down))); }
    void on(const surface::Text& t) { heard_.push_back(std::format("text {} {}", t.surface, t.text)); }
    void on(const surface::Offer& o) { offer_ = o; }

    Room&                      room_;
    std::uint64_t              run_ { 0 };
    std::shared_ptr<link::End> end_;
    mutable std::mutex         mutex_;
    std::vector<std::string>   heard_;
    std::uint32_t              typed_to_ { 0 };
    bool                       down_ { false };
    surface::Offer             offer_;
    std::uint64_t              act_ { 0 };
    std::jthread               hears_;
};

constexpr odesk::layout::Rect kLeft{0, 40, 400, 326}, kMiddle{420, 40, 400, 326}, kRight{840, 40, 400, 326};

}  // namespace

UTest Participants__AnAgentWorksInItsWindowWhileThePersonIsTypedToInTheirs{"Participants.AnAgentWorksInItsWindowWhileThePersonIsTypedToInTheirs", tag{"participants"}, [] {
    Room       room;
    Program    notes{room, "notes"}, mail{room, "mail"};
    const auto theirs = notes.opens(1, "Notes", kLeft), its = mail.opens(1, "Mail", kMiddle);
    room.person.clicks(room.own(), 100, 200);
    expect(sooner([&] { return notes.count("lets_go") == 1 && notes.typed_to() == 1 && mail.typed_to() == 0; }));
    notes.forgets(), mail.forgets();
    const auto pointed = room.desktop->pointed();
    const auto came = room.does({.who = "agent:ada", .window = its, .steps = {Act::Point{40, 30}, Act::Press{button::left, 2}, Act::Write{"hello"}, Act::Key{'s', mod::ctrl}, Act::Turn{0, 3}, Act::Drag{140, 80, button::left}}});
    expect(came.why.empty() && came.steps == 6) << came.why;
    expect(sooner([&] { return mail.count("lets_go") == 3; }));
    const auto heard = mail.heard();
    expect(mail.count("typed_to 1") == 1 && mail.count("presses 1 40,30") == 3 && mail.count("text 1 hello") == 1 && mail.count("key 1 73 ") == 1 && mail.count("wheel 1 0 360") == 1) << std::format("{}", heard);
    expect(mail.count("drags") >= 8 && heard.back() == "lets_go 1 140,80") << "what is held goes along to where it is let go: " << heard.back();
    // The person: typed to where they were, their pointer where it was, and nothing came to their window.
    const auto after = room.desktop->pointed();
    expect(notes.heard().empty() && notes.typed_to() == 1) << std::format("{}", notes.heard());
    expect(after.window == theirs && after.typed_to == theirs && after.x == pointed.x && after.y == pointed.y);
    expect(notes.facts("Notes").focused && !mail.facts("Mail").focused);
    const auto facts = room.desktop->facts();
    expect(fatal(facts.participants.size() == 1));
    const auto& ada = facts.participants[0];
    expect(ada.who == "agent:ada" && ada.window == its && ada.does.empty() && ada.acts == 6 && std::abs(ada.x - (kMiddle.x + 140)) < 1.5 && std::abs(ada.y - (kMiddle.y + 26 + 80)) < 1.5) << std::format("{} {},{}", ada.window, ada.x, ada.y);
    // And the person writes on, as if nothing had been.
    room.person.writes(room.own(), "on");
    expect(sooner([&] { return notes.count("text 1 on") == 1; }) && mail.count("text") == 1);
}};

// The condition this is built for: two agents and a person click, drag and write in three windows at once, a thousand times
// each, and nothing of it comes to a window of another's.
UTest Participants__ThreeWorkAtOnceAndNothingComesToAnothersWindow{"Participants.ThreeWorkAtOnceAndNothingComesToAnothersWindow", tag{"participants"}, [] {
    constexpr int kTimes = 1000;
    Room          room{50us};
    Program       notes{room, "notes"}, mail{room, "mail"}, sheet{room, "sheet"};
    notes.opens(1, "Notes", kLeft);
    const std::array at{mail.opens(1, "Mail", kMiddle), sheet.opens(1, "Sheet", kRight)};
    const std::array<Program*, 2> of{&mail, &sheet};
    const auto        own = room.own();
    room.person.clicks(own, 100, 200);
    expect(sooner([&] { return notes.count("lets_go") == 1 && notes.typed_to() == 1; }));
    for (auto* const each : {&notes, &mail, &sheet}) each->forgets();

    std::array<std::jthread, 2> agents;
    std::array<int, 2>          whole{};
    for (std::size_t i = 0; i < 2; ++i)
        agents[i] = std::jthread{[&, i] {
            std::minstd_rand chance(static_cast<unsigned>(7 + i));
            const auto somewhere = [&](double most) { return static_cast<double>(chance() % static_cast<unsigned>(most)); };
            for (int n = 0; n < kTimes; ++n) {
                const auto came = room.does({.who = std::format("agent:{}", i), .window = at[i], .steps = {Act::Point{somewhere(390), somewhere(290)}, Act::Press{button::left}, Act::Write{std::format("{}-{}", i, n)}, Act::Drag{somewhere(390), somewhere(290), button::left}}});
                if (came.why.empty()) ++whole[i];
                else if (whole[i] == n) std::println("      agent {} at {}: {}", i, n, came.why);
            }
        }};
    std::minstd_rand chance(3);
    int              touched = 0;
    for (int n = 0; n < kTimes; ++n) {
        const auto x = 10.0 + chance() % 370, y = 80.0 + chance() % 270;
        room.person.clicks(own, x, y);
        room.person.writes(own, "p");
        room.person.presses(own, button::left, true), room.person.points(own, 10.0 + chance() % 370, 80.0 + chance() % 270), room.person.presses(own, button::left, false);
        const auto pointed = room.desktop->pointed();
        if (pointed.typed_to != notes.window("Notes") || pointed.window != notes.window("Notes")) ++touched;
    }
    for (auto& each : agents) each.join();
    expect(whole[0] == kTimes && whole[1] == kTimes) << std::format("{} {}", whole[0], whole[1]);
    expect(touched == 0) << touched;
    expect(sooner([&] { return notes.count("lets_go") == 2 * kTimes; })) << notes.count("lets_go");
    expect(notes.count("presses") == 2 * kTimes && notes.count("typed_to") == 0 && notes.count("left") == 0) << "nobody took the person's keyboard, for a moment";
    for (const auto& each : notes.heard()) expect(!each.starts_with("text") || each == "text 1 p") << each;
    for (std::size_t i = 0; i < 2; ++i) {
        expect(sooner([&] { return of[i]->count("lets_go") == 2 * kTimes; })) << of[i]->count("lets_go");
        expect(of[i]->count("presses") == 2 * kTimes);
        int next = 0;
        for (const auto& each : of[i]->heard())
            if (each.starts_with("text ")) expect(each == std::format("text 1 {}-{}", i, next++)) << each;
        expect(next == kTimes) << next;
    }
}};

UTest Participants__ThePersonIsWaitedForAndNeverWaits{"Participants.ThePersonIsWaitedForAndNeverWaits", tag{"participants"}, [] {
    Room       room{20ms};
    Program    notes{room, "notes"};
    const auto id = notes.opens(1, "Notes", kLeft);
    room.person.clicks(room.own(), 100, 200);
    expect(sooner([&] { return notes.count("lets_go") == 1; }));
    const auto refused = room.does({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}, Act::Press{button::left}}});
    expect(refused.person && refused.steps == 0 && refused.again.count() > 0.5 && refused.again.count() <= 2) << std::format("{} {}", refused.why, refused.again.count());
    expect(notes.count("presses") == 1) << "nothing of it was done";
    std::this_thread::sleep_for(std::chrono::duration_cast<std::chrono::milliseconds>(refused.again) + 20ms);
    // Its turn now; and the person comes in the middle of it.
    notes.forgets();
    const auto number = room.desktop->act({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}, Act::Drag{300, 200, button::left}, Act::Write{"never"}}});
    expect(sooner([&] { return notes.count("drags") >= 2; }));
    room.person.clicks(room.own(), 200, 300);
    const auto cut = room.came_of(number);
    expect(fatal(cut.has_value()));
    expect(cut->person && cut->steps == 1) << std::format("{} {}", cut->why, cut->steps);
    expect(sooner([&] { return notes.count("lets_go") == 2; }));
    const auto heard = notes.heard();
    std::vector<std::string> presses;
    for (const auto& each : heard)
        if (each.starts_with("presses") || each.starts_with("lets_go")) presses.push_back(each);
    expect(fatal(presses.size() == 4)) << std::format("{}", heard);
    expect(presses[0] == "presses 1 40,30" && presses[1].starts_with("lets_go") && presses[2] == "presses 1 200,234" && presses[3] == "lets_go 1 200,234") << std::format("what the agent held is let go before the person presses: {}", presses);
    expect(notes.count("text") == 0);
    // Where the person only looks on, an agent works in their window, and it is theirs again afterwards.
    std::this_thread::sleep_for(2100ms);
    notes.forgets();
    expect(room.does({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}, Act::Press{button::left}}}).why.empty());
    room.person.points(room.own(), 201, 300);
    expect(sooner([&] { return notes.count("moves 1 201,234") == 1; })) << std::format("{}", notes.heard());
    expect(notes.typed_to() == 1);
}};

UTest Participants__WhatTwoAgentsDoInOneProgramIsNotMixed{"Participants.WhatTwoAgentsDoInOneProgramIsNotMixed", tag{"participants"}, [] {
    Room       room{200us};
    Program    sheet{room, "sheet"};
    const auto id = sheet.opens(1, "Sheet", kLeft);
    std::vector<std::uint64_t> all;
    for (int n = 0; n < 40; ++n)
        for (const int who : {0, 1})
            all.push_back(room.desktop->act({.who = std::format("agent:{}", who), .window = id, .steps = {Act::Point{10.0 + who * 100, 10.0 + n}, Act::Press{button::left}, Act::Write{std::format("{}-{}", who, n)}}}));
    for (const auto number : all) {
        const auto came = room.came_of(number);
        expect(came && came->why.empty()) << (came ? came->why : "never");
    }
    expect(sooner([&] { return sheet.count("text") == 80; }));
    std::string last;
    std::size_t right = 0;
    for (const auto& each : sheet.heard()) {
        if (each.starts_with("presses")) last = each;
        else if (each.starts_with("text 1 ")) right += last == std::format("presses 1 {},{}", 10 + (each[7] - '0') * 100, 10 + std::stoi(each.substr(9)));
    }
    expect(right == 80) << std::format("each wrote where it had pressed itself: {}", right);
    // Who did not say where, after another was there, is not let write just anywhere.
    const auto lost = room.does({.who = "agent:0", .window = id, .steps = {Act::Write{"where?"}}});
    expect(!lost.why.empty() && !lost.person && sheet.count("text") == 80) << lost.why;
    expect(room.does({.who = "agent:1", .window = id, .steps = {Act::Write{"here"}}}).why.empty()) << "the one who was there last goes on";
}};

UTest Participants__EachPastesWhatTheyCopied{"Participants.EachPastesWhatTheyCopied", tag{"participants"}, [] {
    Room              room{200us};
    Program           notes{room, "notes"}, mail{room, "mail"};
    const std::string type = "text/plain;charset=utf-8";
    notes.opens(1, "Notes", kLeft);
    const auto id = mail.opens(1, "Mail", kMiddle);
    // The person copies in one; an agent in the other.
    room.person.clicks(room.own(), 100, 200);
    expect(sooner([&] { return notes.count("lets_go") == 1 && notes.act() != 0; }));
    notes.says(surface::Offer{.number = 5, .act = notes.act(), .types = {type}});
    expect(sooner([&] { return room.person.displays().copied() == std::vector{type}; })) << "what the person copied is the system's";
    expect(room.does({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}, Act::Press{button::left}}}).why.empty());
    expect(sooner([&] { return mail.count("lets_go") == 1; }));
    const auto empty = mail.offer();
    expect(empty.types.empty()) << "an agent does not come by what the person copied";
    mail.says(surface::Offer{.number = 9, .act = mail.act(), .types = {"text/html"}});
    std::this_thread::sleep_for(100ms);
    expect(room.person.displays().copied() == std::vector{type}) << "and what it copies takes nothing from the person";
    // The person comes to that program: it is offered theirs.
    room.person.clicks(room.own(), kMiddle.x + 100, 200);
    expect(sooner([&] { return mail.offer().types == std::vector{type}; }));
    std::this_thread::sleep_for(2100ms);
    // And the agent in the person's: what it copied itself.
    expect(room.does({.who = "agent:ada", .window = notes.window("Notes"), .steps = {Act::Point{40, 30}, Act::Press{button::left}}}).why.empty());
    expect(sooner([&] { return notes.offer().types == std::vector<std::string>{"text/html"}; }));
}};

UTest Participants__WhatAnAgentOpensTakesNothingFromThePerson{"Participants.WhatAnAgentOpensTakesNothingFromThePerson", tag{"participants"}, [] {
    Room       room{200us};
    Program    notes{room, "notes"}, mail{room, "mail"};
    const auto theirs = notes.opens(1, "Notes", kLeft), its = mail.opens(1, "Mail", kMiddle);
    room.person.clicks(room.own(), 100, 200);
    expect(sooner([&] { return notes.count("lets_go") == 1 && notes.typed_to() == 1; }));
    notes.forgets();
    // A menu of the person's is open.
    notes.says(surface::Pop{.surface = 2, .of = 1, .x = opensal::fine(50), .y = opensal::fine(50), .wide = 0, .high = 0, .takes = surface::Takes::pointer, .width = 100, .height = 80});
    expect(sooner([&] { return notes.facts("Notes").surfaces.size() == 2; }));
    expect(room.does({.who = "agent:ada", .window = its, .steps = {Act::Point{40, 30}, Act::Press{button::left}}}).why.empty());
    expect(notes.facts("Notes").surfaces.size() == 2) << "an agent that presses elsewhere closes no menu of the person's";
    // It opens a dialog and a window: it is typed to there, the person where they were.
    mail.says(surface::Open{.surface = 2, .of = 1, .modal = true, .title = "Send?", .width = 200, .height = 100});
    expect(sooner([&] { return mail.typed_to() == 2; }));
    mail.says(surface::Open{.surface = 3, .title = "Another", .width = 300, .height = 200});
    expect(sooner([&] { return mail.window("Another") != 0; }));
    const auto pointed = room.desktop->pointed();
    expect(pointed.typed_to == theirs && notes.typed_to() == 1 && notes.count("left") == 0) << std::format("{}", notes.heard());
    // What a dialog keeps from the person it keeps from an agent.
    const auto kept = room.does({.who = "agent:ada", .window = its, .steps = {Act::Point{5, 5}}});
    expect(!kept.why.empty()) << "a dialog waits";
    expect(room.does({.who = "agent:ada", .window = its, .steps = {Act::Key{opensal::keys::sym::enter, 0}}}).why.empty());
    expect(sooner([&] { return mail.count("key 2 ff0d") == 1; })) << std::format("what it strikes comes to the dialog: {}", mail.heard());
}};

UTest Participants__StoppedTheyLetGoOfEverything{"Participants.StoppedTheyLetGoOfEverything", tag{"participants"}, [] {
    Room       room{20ms};
    Program    notes{room, "notes"};
    const auto id = notes.opens(1, "Notes", kLeft);
    const auto one = room.desktop->act({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}, Act::Drag{300, 200, button::left}}});
    const auto two = room.desktop->act({.who = "agent:bo", .window = id, .steps = {Act::Point{40, 30}}});
    expect(sooner([&] { return notes.count("drags") >= 2; }));
    room.desktop->trusted({.agents = 2, .stopped = true});
    const auto first = room.came_of(one), second = room.came_of(two);
    expect(first && second && !first->why.empty() && !second->why.empty());
    expect(sooner([&] { return notes.count("lets_go") == 1; }) && room.desktop->facts().participants.empty()) << "what one held is let go, and no pointer of theirs is there";
    expect(!room.does({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}}}).why.empty());
    room.desktop->trusted({.agents = 2, .stopped = false});
    expect(room.does({.who = "agent:ada", .window = id, .steps = {Act::Point{40, 30}}}).why.empty());
}};

UTest Participants__AWindowIsSeenAloneBehindOthers{"Participants.AWindowIsSeenAloneBehindOthers", tag{"participants"}, [] {
    Room       room;
    Program    notes{room, "notes"}, mail{room, "mail"};
    const auto behind = notes.opens(1, "Notes", kLeft), before = mail.opens(1, "Mail", {50, 60, 400, 326});
    room.person.clicks(room.own(), 300, 300);
    odesk::Style style;
    style.title = 0xff112233, style.title_focused = 0xff445566;
    room.desktop->style(style);
    const auto at = notes.facts("Notes").at;
    const auto whole = room.desktop->picture(at), alone = room.desktop->picture(at, behind);
    const auto has = [](const odesk::Desktop::Picture& p, std::uint32_t colour) { return std::ranges::contains(p.pixels, colour); };
    expect(has(whole, 0xff445566) && !has(alone, 0xff445566) && has(alone, 0xff112233)) << "nothing of the one before it is in its picture";
    // And it is worked in there, while the person has the other before them.
    expect(room.does({.who = "agent:ada", .window = behind, .steps = {Act::Point{300, 200}, Act::Press{button::left}}}).why.empty());
    expect(sooner([&] { return notes.count("lets_go 1 300,200") == 1; }) && room.desktop->pointed().typed_to == before && mail.count("lets_go") == 1);
    const auto gone = room.does({.who = "agent:ada", .window = 99, .steps = {Act::Point{1, 1}}});
    expect(!gone.why.empty() && gone.steps == 0);
    expect(room.desktop->put_away(behind, true));
    expect(!room.does({.who = "agent:ada", .window = behind, .steps = {Act::Point{1, 1}}}).why.empty()) << "one that is not seen is not worked in";
}};

UTest Participants__AHandGoesAlong{"Participants.AHandGoesAlong", tag{"participants"}, [] {
    using odesk::participant::Moment;
    const opensal::keys::Layout layout;
    const auto drag = odesk::participant::moments(Act::Drag{100, 50, button::left}, 0, 0, layout);
    expect(drag.size() == 12 && drag.front().down && !drag.back().down && drag[1].x == 10 && drag[10].x == 100 && drag[10].y == 50);
    std::vector<std::pair<std::uint32_t, bool>> keys;
    for (const auto& each : odesk::participant::moments(Act::Key{'V', mod::ctrl}, 0, 0, layout)) keys.emplace_back(each.code, each.down);
    expect(keys == std::vector<std::pair<std::uint32_t, bool>>{{29, true}, {42, true}, {47, true}, {47, false}, {42, false}, {29, false}}) << "what is held goes down first and comes up last";
    expect(odesk::participant::moments(Act::Key{0x12345678, 0}, 0, 0, layout).empty());
    expect(odesk::participant::moments(Act::Press{button::right, 3}, 0, 0, layout).size() == 6);
}};
