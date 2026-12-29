// odesk.core: a program upon the desktop is held to what opensal's own checks hold any provider to, and what is between several
// of them: who is typed to, what lies before what, one clipboard, and that the end of one is nobody else's.
import std;
import mcpplibs.mtest;
import opensal.conformance.surface;
import opensal.keys;
import osal.headless;
import odesk.core;
import openkal.fs;
import openkal.types;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace surface = opensal::surface;
namespace link = openhal::link;
namespace provider = openhal::provider;
namespace input = openhal::input;
namespace ev = openhal::input::ev;
namespace is = opensal::is;
namespace button = opensal::button;
using odesk::layout::Rect;

namespace {

// Nothing is waited for longer than that; whoever waits is told sooner.
bool sooner(auto is_so) {
    for (int i = 0; i < 1000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

// A folder of a test's own, gone with it.
struct Folder {
    Folder() { std::filesystem::create_directories(path); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    ~Folder() {
        std::error_code left;
        std::filesystem::remove_all(path, left);
    }
    std::filesystem::path path = std::filesystem::temp_directory_path() / std::format("odesk-core-{}", std::chrono::steady_clock::now().time_since_epoch().count());
};

// A desktop in a window of displays in memory, with a person before it.
struct Room {
    osal::Headless                  person;
    std::unique_ptr<odesk::Desktop> desktop;
    std::jthread                    turns;

    explicit Room(std::uint32_t density = 120, odesk::layout::Rule rule = odesk::layout::Rule::stack) : person{{.density = density}} {
        odesk::layout::Options layout;
        layout.rule = rule;
        auto made = odesk::Desktop::upon(person.stage(), {.layout = layout});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        desktop = *std::move(made);
        turns = std::jthread{[this](std::stop_token ends) {
            while (!ends.stop_requested() && desktop->turn(100ms)) {}
        }};
        expect(fatal(sooner([&] { return !person.windows().empty(); }))) << "the desktop is seen";
    }
    ~Room() {
        turns.request_stop();
        desktop->wake();
        turns.join();
    }
    std::uint32_t own() const { return person.windows().front().surface; }        // the desktop's window, of what is beneath
    double        scale() const {
        const auto seen = person.sees(own());
        return seen ? seen->width / 1280.0 : 1.0;
    }
};

// A program that says and hears opensal's messages, and what a person does to it.
class Desk {
public:
    explicit Desk(std::shared_ptr<Room> room, odesk::Run run = {.name = "a program", .actor = {}, .confined = {}}) : room_{std::move(room)} {
        auto ends = link::End::pair();
        expect(fatal(ends.has_value()));
        run_ = room_->desktop->admit(std::move(ends->second), std::move(run));
        program_ = std::move(ends->first);
        inbox_ = std::make_unique<link::Inbox>(program_);
    }
    ~Desk() {
        inbox_.reset();
        program_.reset();
    }

    std::span<std::byte> memory(std::uint64_t bytes) {
        auto shared = link::Shared::make(bytes);
        return shared ? made_.emplace_back(*std::move(shared))->bytes() : std::span<std::byte>{};
    }
    void send(const surface::Message& message) {
        const bool file = provider::handles_of(message) == 1 && !made_.empty();
        program_->send(surface::encode(message), file ? std::span(&made_.back()->file(), 1) : std::span<const link::Held>{});
    }
    std::optional<surface::Message> receive() { return receive(10s); }
    std::optional<surface::Message> receive(std::chrono::nanoseconds most) {
        auto received = inbox_->wait(most);
        if (!received) return std::nullopt;
        auto message = surface::decode(received->bytes);
        if (!message) return std::nullopt;
        came_ = std::move(received->handles);
        return *std::move(message);
    }
    std::vector<std::string> contents() const {
        std::vector<std::string> all;
        for (const auto& held : came_) {
            kal_node_info info{};
            info.self_size = sizeof info;
            const bool sized = kal_fs_file_info(kal_file{held.file()}, kal::fs::field::size, &info) == kal_ok;
            const auto mapped = sized && info.size ? link::Shared::map(held, info.size, false) : std::unexpected(std::string{});
            const auto bytes = mapped ? (*mapped)->bytes() : std::span<std::byte>{};
            all.emplace_back(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }
        return all;
    }
    void gives(std::uint64_t number, const std::string& type, const std::string& what) {
        const auto bytes = memory(link::Shared::unit());
        std::ranges::copy(std::as_bytes(std::span(what)), bytes.begin());
        send(surface::Give{number, type, true, what.size()});
    }
    bool shortens() { return !made_.empty() && kal_fs_truncate(kal_file{made_.back()->file().file()}, 0) == kal_ok; }

    // A person, whose hands are upon the desktop's own window.
    bool types(std::uint32_t, std::uint32_t code, bool down) { return room_->person.keys(room_->own(), code, down); }
    bool points(std::uint32_t number, double x, double y) {
        // A person points at what they see: the two windows of the checks lie side by side.
        for (const auto n : {1u, 2u})
            if (const auto w = window(n); w && w->at.x != (n - 1) * 640.0 && !w->fullscreen && !w->maximized) room_->desktop->place(w->id, {(n - 1) * 640.0, 40, w->at.width, w->at.height});
        const auto s = still(number);
        return s && room_->person.points(room_->own(), s->at.x + x, s->at.y + y);
    }
    bool presses(std::uint32_t, std::uint32_t which, bool down) { return room_->person.presses(room_->own(), which, down); }
    bool turns(std::uint32_t, std::int32_t down) {
        room_->person.displays().presses(osal::display_of(room_->own()), {{ev::rel, ev::rel_wheel_hi, -down}});
        return true;
    }
    bool writes(std::uint32_t, const std::string& text, bool typed) {
        const auto display = osal::display_of(room_->own());
        if (!sooner([&] { return room_->person.displays().wants_text(display); })) return false;
        return room_->person.displays().writes(display, text, typed), true;
    }
    bool resizes(std::uint32_t number, std::uint32_t wide, std::uint32_t high) {
        const auto w = window(number);
        if (!w) return false;
        const auto scale = room_->scale();
        return room_->desktop->place(w->id, {w->at.x, w->at.y, wide / scale, high / scale + 26});
    }
    bool closes(std::uint32_t number) {
        const auto w = window(number);
        return w && room_->desktop->close(w->id);
    }
    bool looks_at(std::uint32_t number) {
        room_->person.displays().looks_at(number ? osal::display_of(room_->own()) : 0);
        if (const auto w = window(number)) room_->desktop->focus(w->id);
        return true;
    }
    bool copies(const std::string& type, const std::string& what) {
        const auto bytes = std::as_bytes(std::span(what));
        room_->person.displays().copies(type, {bytes.begin(), bytes.end()});
        return true;
    }
    std::optional<std::string> pastes(const std::string& type) {
        if (!sooner([&] { return std::ranges::contains(room_->person.displays().copied(), type); })) return std::nullopt;
        const auto bytes = room_->person.displays().pastes(type);
        return bytes ? std::optional(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size())) : std::nullopt;
    }
    bool drops(std::uint32_t number, double x, double y, const std::string& name, const std::string& what) {
        const auto s = at(number);
        if (!s) return false;
        const auto file = files_.emplace().path / name;
        std::ofstream{file, std::ios::binary} << what;
        return room_->person.drops(room_->own(), s->at.x + x, s->at.y + y, {file});
    }
    // What a person sees of it: its part of the desktop's picture.
    std::optional<opensal::conformance::Sight> sees(std::uint32_t number) {
        const auto s = at(number);
        const auto seen = room_->person.sees(room_->own());
        if (!s || !seen) return std::nullopt;
        const auto scale = room_->scale();
        const auto left = std::lround(s->at.x * scale), top = std::lround(s->at.y * scale), wide = std::lround(s->at.width * scale), high = std::lround(s->at.height * scale);
        opensal::conformance::Sight out{static_cast<std::uint32_t>(wide), static_cast<std::uint32_t>(high), {}};
        for (auto y = top; y < top + high; ++y)
            for (auto x = left; x < left + wide; ++x)
                out.pixels.push_back(x < static_cast<long>(seen->width) && y < static_cast<long>(seen->height) ? seen->pixels[static_cast<std::size_t>(y) * seen->width + static_cast<std::size_t>(x)] : 0);
        return out;
    }

    std::optional<odesk::Facts::Window> window(std::uint32_t number) const {
        for (auto& w : room_->desktop->facts().windows)
            if (w.run == run_ && !w.surfaces.empty() && w.surfaces.front().surface == number) return w;
        return std::nullopt;
    }
    // Where it lies once it lies still: a person does not point at what is on its way.
    std::optional<odesk::Facts::Surface> still(std::uint32_t number) const {
        auto before = at(number);
        for (int same = 0, i = 0; same < 3 && i < 100; ++i) {
            std::this_thread::sleep_for(10ms);
            const auto now = at(number);
            same = now.has_value() == before.has_value() && (!now || now->at == before->at) ? same + 1 : 0;
            before = now;
        }
        return before;
    }
    std::optional<odesk::Facts::Surface> at(std::uint32_t number) const {
        for (const auto& w : room_->desktop->facts().windows)
            for (const auto& s : w.surfaces)
                if (w.run == run_ && s.surface == number) return s;
        return std::nullopt;
    }
    bool shut() {
        while (inbox_->next()) {}
        return inbox_->over();
    }
    std::uint64_t run() const { return run_; }
    Room& room() { return *room_; }

private:
    std::shared_ptr<Room>                      room_;
    std::uint64_t                              run_ { 0 };
    std::shared_ptr<link::End>                 program_;
    std::unique_ptr<link::Inbox>               inbox_;
    std::vector<std::shared_ptr<link::Shared>> made_;
    std::vector<link::Held>                    came_;
    std::optional<Folder>                      files_;
};
static_assert(opensal::conformance::Harness<Desk>);

void held(const opensal::conformance::Report& report) {
    for (const auto& line : report.failed) expect(false) << line;
    expect(report.held > 0) << "something was checked";
    std::println("      {} held", report.held);
}

template <class M> std::optional<M> until(Desk& desk, auto is_so) {
    while (auto m = desk.receive())
        if (auto* of = std::get_if<M>(&*m); of && is_so(*of)) return std::move(*of);
    return std::nullopt;
}
surface::State window(Desk& desk, surface::Open open) {
    const auto n = open.surface;
    desk.send(open);
    const auto state = until<surface::State>(desk, [&](const surface::State& s) { return s.surface == n && (s.flags & is::typed_to) && (s.flags & is::seen) && s.size != 0; });
    expect(fatal(state.has_value())) << open.title;
    return *state;
}
// All of a window in one colour, said once it was shown.
// Memory is given in whole units, which are larger on some systems.
std::uint64_t whole_units(std::uint64_t bytes) { return (bytes + link::Shared::unit() - 1) / link::Shared::unit() * link::Shared::unit(); }
void paints(Desk& desk, std::uint32_t number, const surface::State& state, std::uint32_t colour, std::uint32_t memory) {
    const auto bytes = whole_units(std::uint64_t{state.wide} * state.high * 4);
    const auto into = desk.memory(bytes);
    std::ranges::fill(std::span(reinterpret_cast<std::uint32_t*>(into.data()), std::size_t{state.wide} * state.high), colour);
    desk.send(provider::Memory{memory, bytes});
    desk.send(surface::Frame{number, memory, state.size, memory, 0, state.wide * 4, state.wide, state.high, {}});
    expect(until<surface::Shown>(desk, [&](const surface::Shown& s) { return s.number == memory; }).has_value());
}
std::shared_ptr<Room> room(std::uint32_t density = 120) { return std::make_shared<Room>(density); }

}  // namespace

UTest Desktop__WindowsHold{"Desktop.WindowsHold", tag{"desktop"}, [] {
    for (const auto density : {120u, 180u}) {
        Desk desk{room(density)};
        held(opensal::conformance::check_windows(desk));
    }
}};
UTest Desktop__InputHolds{"Desktop.InputHolds", tag{"desktop"}, [] {
    for (const auto density : {120u, 160u}) {
        Desk desk{room(density)};
        held(opensal::conformance::check_input(desk));
    }
}};
UTest Desktop__ActsHold{"Desktop.ActsHold", tag{"desktop"}, [] {
    Desk desk{room()};
    held(opensal::conformance::check_acts(desk));
}};
UTest Desktop__ActsHoldWhereAProgramIsConfined{"Desktop.ActsHoldWhereAProgramIsConfined", tag{"desktop"}, [] {
    Desk desk{room(), {.name = "a program", .actor = {}, .confined = "devbox"}};
    held(opensal::conformance::check_acts(desk, true));
}};
UTest Desktop__PopupsHold{"Desktop.PopupsHold", tag{"desktop"}, [] {
    Desk desk{room()};
    held(opensal::conformance::check_popups(desk));
}};
UTest Desktop__WhatDoesNotFitEndsIt{"Desktop.WhatDoesNotFitEndsIt", tag{"desktop"}, [] {
    const auto one = room();
    held(opensal::conformance::check_untrusted([&] { return std::make_unique<Desk>(one); }));
}};

UTest Desktop__TwoProgramsShareOnePlane{"Desktop.TwoProgramsShareOnePlane", tag{"desktop"}, [] {
    const auto one = room();
    Desk       notes{one, {.name = "notes", .actor = "agent:dev", .confined = {}}}, mail{one, {.name = "mail", .actor = {}, .confined = {}}};
    paints(notes, 1, window(notes, {.surface = 1, .title = "Notes", .width = 400, .height = 300}), 0xffff0000, 1);
    paints(mail, 1, window(mail, {.surface = 1, .title = "Mail", .width = 400, .height = 300}), 0xff00ff00, 1);
    const auto facts = one->desktop->facts();
    expect(fatal(facts.windows.size() == 2 && facts.programs.size() == 2));
    expect(facts.windows[0].title == "Notes" && facts.windows[1].title == "Mail" && facts.windows[1].focused && !facts.windows[0].focused);
    expect(facts.programs[0].actor == "agent:dev") << "who a program acts for is whoever started it says";
    // The one that was before is told, and hears no key; the other hears it.
    expect(until<surface::State>(notes, [](const surface::State& s) { return !(s.flags & is::typed_to); }).has_value());
    mail.types(1, 30, true), mail.types(1, 30, false);
    expect(until<surface::Key>(mail, [](const surface::Key& k) { return k.symbol == 'a'; }).has_value());
    const auto version = facts.version;
    expect(one->desktop->focus(facts.windows[0].id));
    expect(until<surface::State>(notes, [](const surface::State& s) { return (s.flags & is::typed_to) != 0; }).has_value());
    expect(one->desktop->version() > version) << "and whoever asks sees that something is other";
    // Both are drawn, the one that is typed to above.
    expect(one->desktop->place(facts.windows[0].id, {100, 100, 400, 326}) && one->desktop->place(facts.windows[1].id, {300, 200, 400, 326}));
    const auto colour = [&](double x, double y) {
        const auto seen = one->person.sees(one->own());
        return seen ? seen->pixels[static_cast<std::size_t>(y) * seen->width + static_cast<std::size_t>(x)] : 0u;
    };
    expect(sooner([&] { return colour(350, 300) == 0xffff0000 && colour(600, 400) == 0xff00ff00; })) << std::format("{:x} {:x}", colour(350, 300), colour(600, 400));
}};

UTest Desktop__WhatOneCopiesAnotherPastes{"Desktop.WhatOneCopiesAnotherPastes", tag{"desktop"}, [] {
    const auto one = room();
    Desk       from{one}, to{one};
    window(from, {.surface = 1, .title = "from", .width = 400, .height = 300});
    from.points(1, 50, 50), from.presses(1, button::left, true), from.presses(1, button::left, false);
    const auto press = until<surface::Pointer>(from, [](const surface::Pointer& p) { return p.does == surface::Does::presses; });
    expect(fatal(press.has_value()));
    const std::string type = "text/plain;charset=utf-8";
    from.send(surface::Offer{.number = 3, .act = press->act, .types = {type}});
    window(to, {.surface = 1, .title = "to", .width = 400, .height = 300});
    const auto offer = until<surface::Offer>(to, [](const surface::Offer& o) { return !o.types.empty(); });
    expect(fatal(offer.has_value()));
    to.points(1, 50, 50), to.presses(1, button::left, true), to.presses(1, button::left, false);
    const auto wants = until<surface::Pointer>(to, [](const surface::Pointer& p) { return p.does == surface::Does::presses; });
    expect(fatal(wants.has_value()));
    to.send(surface::Ask{offer->number, type, wants->act});
    const auto ask = until<surface::Ask>(from, [](const surface::Ask&) { return true; });
    expect(fatal(ask && ask->number == 3 && ask->type == type));
    from.gives(3, type, "words");
    const auto give = until<surface::Give>(to, [](const surface::Give&) { return true; });
    expect((give && give->there && give->number == offer->number && to.contents().front().starts_with("words")));
}};

UTest Desktop__TheEndOfOneIsNobodyElses{"Desktop.TheEndOfOneIsNobodyElses", tag{"desktop"}, [] {
    const auto one = room();
    Desk       stays{one};
    const auto state = window(stays, {.surface = 1, .title = "stays", .width = 400, .height = 300});
    {
        Desk goes{one};
        const auto its = window(goes, {.surface = 1, .title = "goes", .width = 400, .height = 300});
        paints(goes, 1, its, 0xff0000ff, 1);
        // Its file is shorter than it said: what it draws next ends it, and it alone. Windows lets nobody shorten a file that
        // is mapped, and macOS gives memory its length once for good: there it ends by leaving.
        if (goes.shortens()) {
            goes.send(surface::Frame{1, 2, its.size, 1, 0, its.wide * 4, its.wide, its.high, {}});
            expect(sooner([&] { return goes.shut(); }));
        }
    }
    expect(sooner([&] { return one->desktop->facts().programs.size() == 1; }));
    const auto facts = one->desktop->facts();
    expect((facts.windows.size() == 1 && facts.windows[0].title == "stays" && facts.windows[0].focused));
    paints(stays, 1, state, 0xff00ff00, 1);
    Desk another{one};
    window(another, {.surface = 1, .title = "another", .width = 400, .height = 300});
    expect(another.run() != stays.run());
    expect(one->desktop->dismiss(another.run()) && sooner([&] { return another.shut(); }));
}};

UTest Desktop__AHandMovesAWindowByItsTitleAndResizesItByItsEdge{"Desktop.AHandMovesAWindowByItsTitleAndResizesItByItsEdge", tag{"desktop"}, [] {
    const auto one = room();
    Desk       desk{one};
    window(desk, {.surface = 1, .title = "held", .width = 400, .height = 300});
    const auto id = desk.window(1)->id;
    expect(one->desktop->place(id, {100, 100, 400, 326}));
    auto& d = *one->desktop;
    d.points(200, 112), d.presses(button::left, true), d.points(230, 140), d.points(260, 162), d.presses(button::left, false);
    const auto moved = desk.window(1)->at;
    expect(std::abs(moved.x - 160) < 1.5 && std::abs(moved.y - 150) < 1.5 && moved.width == 400) << std::format("{} {} {}", moved.x, moved.y, moved.width);
    d.points(moved.x + 399, moved.y + 325), d.presses(button::left, true), d.points(moved.x + 499, moved.y + 385), d.presses(button::left, false);
    const auto larger = desk.window(1)->at;
    expect(std::abs(larger.width - 500) < 1.5 && std::abs(larger.height - 386) < 1.5 && larger.x == moved.x) << std::format("{} {}", larger.width, larger.height);
    expect(until<surface::State>(desk, [](const surface::State& s) { return s.wide == 500; }).has_value()) << "and its program is told";
    // Its last button closes it, where its program agrees.
    d.points(larger.x + larger.width - 14, larger.y + 13), d.presses(button::left, true), d.presses(button::left, false);
    expect(until<surface::Asked>(desk, [](const surface::Asked&) { return true; }).has_value());
}};

// A finger comes down, goes along so many steps of so long, and is lifted.
void strokes(Room& one, std::vector<std::pair<double, double>> through, std::chrono::milliseconds each = 8ms, std::chrono::milliseconds rests = 0ms) {
    auto&      person = one.person.displays();
    const auto display = osal::display_of(one.own());
    const auto at = [&](std::pair<double, double> to) {
        return std::array{input::Event{ev::abs, ev::abs_touch_x, static_cast<std::int32_t>(to.first / 1280 * input::kAxisMost)}, input::Event{ev::abs, ev::abs_touch_y, static_cast<std::int32_t>(to.second / 800 * input::kAxisMost)}};
    };
    auto to = at(through.front());
    person.touches(display, {{ev::abs, ev::abs_slot, 0}, {ev::abs, ev::abs_tracking, 7}, to[0], to[1]});
    std::this_thread::sleep_for(rests);
    for (const auto& next : through | std::views::drop(1)) {
        std::this_thread::sleep_for(each);
        to = at(next);
        person.touches(display, {{ev::abs, ev::abs_slot, 0}, to[0], to[1]});
    }
    person.touches(display, {{ev::abs, ev::abs_slot, 0}, {ev::abs, ev::abs_tracking, -1}});
}

UTest Desktop__AFingerUponATitleIsAHandAndUponAProgramTheProgramsOwn{"Desktop.AFingerUponATitleIsAHandAndUponAProgramTheProgramsOwn", tag{"desktop"}, [] {
    const auto one = room();
    Desk       desk{one};
    window(desk, {.surface = 1, .title = "held", .width = 400, .height = 300});
    const auto id = desk.window(1)->id;
    expect(one->desktop->place(id, {100, 100, 400, 326}));
    strokes(*one, {{200, 112}, {230, 140}, {260, 162}});
    expect(sooner([&] { const auto now = desk.window(1)->at; return std::abs(now.x - 160) < 1.5 && std::abs(now.y - 150) < 1.5 && !desk.window(1)->held; })) << std::format("{} {}", desk.window(1)->at.x, desk.window(1)->at.y);
    const auto at = desk.window(1)->at;
    strokes(*one, {{at.x + 50, at.y + 126}, {at.x + 60, at.y + 126}});
    const auto finger = until<surface::Touch>(desk, [](const surface::Touch&) { return true; });
    expect(finger && std::abs(opensal::logical(finger->x) - 50) < 1 && std::abs(opensal::logical(finger->y) - 100) < 1) << "a program is told where upon itself";
    expect(desk.window(1)->at == at) << "and its window stays";
    strokes(*one, {{at.x + at.width - 14, at.y + 13}});
    expect(until<surface::Asked>(desk, [](const surface::Asked&) { return true; }).has_value()) << "the last button of a title closes, by a finger too";
}};

UTest Desktop__AFingerAlongATitleGoesFromAWindowToTheNext{"Desktop.AFingerAlongATitleGoesFromAWindowToTheNext", tag{"desktop"}, [] {
    // Three that are each all of the screen: a window at a time, as upon a telephone.
    const auto one = std::make_shared<Room>(120, odesk::layout::Rule::tile);
    Desk       desk{one};
    for (const std::uint32_t n : {1u, 2u, 3u}) {
        window(desk, {.surface = n, .title = std::format("window {}", n), .width = 400, .height = 300});
        one->desktop->maximize(desk.window(n)->id, true);
    }
    const auto there = [&](std::uint32_t n) { return sooner([&] { const auto w = desk.window(n); return w->focused && w->at.x > -1 && w->at.x + w->at.width < 1281; }); };
    expect(fatal(there(3)));
    const auto y = desk.window(3)->at.y + 13;
    strokes(*one, {{200, y}, {400, y}, {600, y}, {800, y}, {1000, y}}, 30ms);
    expect(there(2)) << "more than half of the way: the one before";
    strokes(*one, {{300, y}, {380, y}, {460, y}, {540, y}, {620, y}, {700, y}}, 8ms);
    expect(there(1)) << "less than half of it, and fast";
    strokes(*one, {{900, y}, {860, y}, {820, y}, {780, y}, {780, y}, {780, y}}, 60ms);
    expect(there(1)) << "a little way, and not fast: it goes back";
    strokes(*one, {{300, y}, {600, y}, {900, y}}, 30ms);
    expect(there(1)) << "before the first there is none";
    // One that stays upon the title first picks the window up, as the pointer does.
    strokes(*one, {{300, y}, {320, y}}, 8ms, 450ms);
    expect(there(1));
}};

UTest Desktop__WorkspacesAndThePlane{"Desktop.WorkspacesAndThePlane", tag{"desktop"}, [] {
    const auto one = std::make_shared<Room>(120, odesk::layout::Rule::tile);
    Desk       desk{one};
    window(desk, {.surface = 1, .title = "first", .width = 400, .height = 300});
    window(desk, {.surface = 2, .title = "second", .width = 400, .height = 300});
    auto& d = *one->desktop;
    const auto first = desk.window(1)->id, second = desk.window(2)->id;
    const auto left = desk.window(1)->at, right = desk.window(2)->at;
    expect(left.x < right.x) << "side by side";
    expect(d.place(first, right) && desk.window(1)->at.x > desk.window(2)->at.x) << "where the workspace arranges them, one is put in the place nearest";
    expect(desk.window(2)->focused && !desk.window(1)->focused) << "and the person types on where they typed";
    expect(d.place(first, left) && desk.window(1)->at == left && desk.window(2)->at == right) << "and put back";
    expect(d.fullscreen(first, true) && !d.place(first, right) && d.fullscreen(first, false)) << "one that takes the whole screen has no place";
    expect(d.move_to(second, 2) && desk.window(2)->workspace == 2 && !desk.window(2)->shown);
    expect(until<surface::State>(desk, [](const surface::State& s) { return s.surface == 2 && !(s.flags & is::seen); }).has_value()) << "one that is not seen is told";
    expect(d.focus(second) && d.facts().workspaces.size() == 2 && desk.window(2)->shown && !desk.window(1)->shown) << "to be typed to it is shown";
    expect(d.step_back(true) && d.show_all());
    expect((desk.window(1)->shown && desk.window(2)->shown && d.facts().view == "wuxian")) << "all of the plane";
    expect(!d.step_back(true)) << "what changes nothing is said to";
}};

UTest Desktop__APointerIsWhereItIsAtAnyDensity{"Desktop.APointerIsWhereItIsAtAnyDensity", tag{"desktop"}, [] {
    for (const auto density : {120u, 144u, 160u, 180u, 240u}) {
        Desk desk{room(density)};
        window(desk, {.surface = 1, .title = "one", .width = 320, .height = 200});
        expect(desk.points(1, 50, 40));
        const auto comes = until<surface::Pointer>(desk, [](const surface::Pointer&) { return true; });
        expect(fatal(comes.has_value()));
        const auto x = opensal::logical(comes->x), y = opensal::logical(comes->y);
        const auto w = *desk.window(1);
        expect(std::abs(x - 50) < 1 && std::abs(y - 40) < 1) << std::format("at {}: {} {}, window {} {} {} {}, content {} {}", density, x, y, w.at.x, w.at.y, w.at.width, w.at.height, desk.at(1)->at.x, desk.at(1)->at.y);
    }
}};

UTest Desktop__AProgramComesInAtAPath{"Desktop.AProgramComesInAtAPath", tag{"desktop"}, [] {
    const auto one = room();
    const Folder own;
    const auto   folder = own.path;
    const auto   path   = folder / "agent";
    expect(!one->desktop->listen(folder / "none" / "agent", {}).has_value()) << "where there is no directory";
    const auto listens = one->desktop->listen(path, {.name = "a run", .actor = "agent:dev", .confined = {}});
    expect(fatal(listens.has_value())) << (listens ? "" : listens.error());
    expect(!one->desktop->listen(path, {}).has_value()) << "and nobody else listens there";
    {
        const auto end = link::meet(path.generic_string());
        expect(fatal(end.has_value()));
        expect(sooner([&] { return one->desktop->facts().programs.size() == 1; }));
        expect(one->desktop->facts().programs[0].actor == "agent:dev" && one->desktop->facts().places.size() == 1);
    }
    expect(sooner([&] { return one->desktop->facts().programs.empty(); })) << "one that says nothing and goes is gone";
    expect(one->desktop->listens_no_more(path) && !link::meet(path.generic_string()).has_value());
    // The name of one that ended without a word is no obstacle.
    std::ofstream{path} << "";
    expect(one->desktop->listen(path, {}).has_value());
}};

UTest Desktop__AnInterfaceLiesBeneathAndAboveTheWindows{"Desktop.AnInterfaceLiesBeneathAndAboveTheWindows", tag{"desktop"}, [] {
    const auto one = room();
    Desk       notes{one, {.name = "notes", .actor = {}, .confined = {}}};
    paints(notes, 1, window(notes, {.surface = 1, .title = "Notes", .width = 400, .height = 300}), 0xffff0000, 1);
    const auto id = notes.window(1)->id;
    expect(one->desktop->place(id, {100, 100, 400, 326}));
    const auto colour = [&](double x, double y) {
        const auto seen = one->person.sees(one->own());
        return seen ? seen->pixels[static_cast<std::size_t>(y) * seen->width + static_cast<std::size_t>(x)] : 0u;
    };
    const auto shown = [&](double x, double y, std::uint32_t wanted) {
        expect(sooner([&] { return colour(x, y) == wanted; })) << std::format("at {} {}: {:x}, not {:x}", x, y, colour(x, y), wanted);
    };
    {
        Desk shell{one, {.name = "shell", .actor = {}, .confined = {}, .shell = true}};
        for (const auto& [number, title] : {std::pair{1u, "ground"}, std::pair{2u, "over"}}) shell.send(surface::Open{.surface = number, .bordered = false, .title = title, .width = 100, .height = 100});
        surface::State sizes[2];
        for (const auto n : {0u, 1u}) {
            const auto state = until<surface::State>(shell, [&](const surface::State& s) { return s.surface == n + 1 && s.size != 0 && s.wide == 1280 && s.high == 800; });
            expect(fatal(state.has_value())) << "as large as the screen";
            sizes[n] = *state;
        }
        paints(shell, 1, sizes[0], 0xff0000ff, 1);
        // A strip along the top of the upper one, the rest clear.
        const auto bytes = whole_units(std::uint64_t{1280} * 800 * 4);
        const auto into = shell.memory(bytes);
        std::ranges::fill(std::span(reinterpret_cast<std::uint32_t*>(into.data()), 1280 * 40), 0xff00ff00);
        shell.send(provider::Memory{2, bytes});
        shell.send(surface::Frame{2, 2, sizes[1].size, 2, 0, 1280 * 4, 1280, 800, {}});
        // A pointer moves whether it was drawn already or not.
        for (int n = 0; n < 200; ++n) one->desktop->points(700 + n % 2, 600);
        shown(700, 20, 0xff00ff00), shown(700, 600, 0xff0000ff), shown(200, 300, 0xffff0000);
        const auto facts = one->desktop->facts();
        expect(facts.windows.size() == 1 && facts.programs.size() == 1) << "it is no program among the others";
        // A person points at what they see: the strip, a window beneath the clear part, the ground.
        const auto presses = [&](double x, double y, Desk& desk, std::uint32_t number) {
            one->desktop->points(x, y), one->desktop->presses(button::left, true), one->desktop->presses(button::left, false);
            const auto press = until<surface::Pointer>(desk, [&](const surface::Pointer& p) { return p.does == surface::Does::presses; });
            expect(press && press->surface == number) << std::format("at {} {}", x, y);
        };
        presses(700, 20, shell, 2), presses(200, 300, notes, 1), presses(700, 600, shell, 1);
        // What a person writes in it is its own, whatever happens meanwhile, until it says otherwise.
        const auto typed_to = [&] { return one->desktop->facts().windows[0].surfaces[0].typed_to; };
        one->desktop->focus(id);
        expect(typed_to());
        one->desktop->type_to_interface(true);
        one->desktop->rename(1, "letters");
        expect(!typed_to());
        one->desktop->type_to_interface(false);
        expect(typed_to());
        one->desktop->strikes(125, true), one->desktop->strikes(57, true), one->desktop->strikes(57, false), one->desktop->strikes(125, false);
        expect(!typed_to()) << "Super and the space bar say so";
        const auto space = until<surface::Key>(shell, [](const surface::Key& k) { return k.symbol == ' ' && k.press == surface::Press::down; });
        expect(space && (space->modifiers & opensal::mod::super) != 0) << "and the interface is told the chord, not the space bar alone";
        presses(200, 300, notes, 1);
        expect(typed_to()) << "and a press on a window says otherwise";
        // What it keeps of the screen no window is arranged in.
        one->desktop->room({.top = 40, .right = 0, .bottom = 0, .left = 0});
        one->desktop->maximize(id, true);
        expect(one->desktop->facts().windows[0].at.y >= 40) << one->desktop->facts().windows[0].at.y;
        one->desktop->maximize(id, false), one->desktop->room({});
        // On its way a window is drawn, and pointed at, where its interface says; the facts are where it will be.
        const std::array way{odesk::Presented{id, {600, 400, 400, 326}, 0.5}};
        one->desktop->present(one->desktop->version(), way);
        shown(700, 600, 0xff80007f), shown(200, 300, 0xff0000ff);
        presses(700, 600, notes, 1);
        expect(one->desktop->facts().windows[0].at == Rect{100, 100, 400, 326});
        const auto known = one->desktop->version();
        one->desktop->present(known, way);
        expect(one->desktop->version() == known) << "a step of the way is nothing new to know";
        // Put elsewhere it stays where it is drawn until its interface says how it goes there …
        one->desktop->present(known, {});
        shown(200, 300, 0xffff0000);
        expect(one->desktop->place(id, {600, 400, 400, 326}));
        const auto after = one->desktop->facts();
        expect(after.windows[0].at == Rect{600, 400, 400, 326});
        const std::array begins{odesk::Presented{id, {100, 100, 400, 326}, 1}};
        one->desktop->present(after.version, begins);
        std::this_thread::sleep_for(std::chrono::milliseconds{120});
        expect(colour(200, 300) == 0xffff0000 && colour(700, 600) == 0xff0000ff) << "on its way, for as long as that takes";
        one->desktop->present(after.version, {});
        shown(700, 600, 0xffff0000), shown(200, 300, 0xff0000ff);
        // … and where it says nothing, it is there soon by itself.
        expect(one->desktop->place(id, {100, 100, 400, 326}));
        shown(200, 300, 0xffff0000), shown(700, 600, 0xff0000ff);
    }
    // It is gone: every window is where it is, upon the plain picture.
    shown(200, 300, 0xffff0000);
    expect(sooner([&] { return colour(700, 600) != 0xff0000ff && colour(700, 20) != 0xff00ff00; }));
}};

UTest Desktop__APressThatPutsAMenuAwayIsUponWhatWasPressed{"Desktop.APressThatPutsAMenuAwayIsUponWhatWasPressed", tag{"desktop"}, [] {
    const auto one = room();
    Desk       notes{one, {.name = "notes", .actor = {}, .confined = {}}};
    paints(notes, 1, window(notes, {.surface = 1, .title = "One", .width = 400, .height = 300}), 0xffff0000, 1);
    notes.send(surface::Pop{.surface = 2, .of = 1, .x = 20, .y = 20, .wide = 60, .high = 16, .side = opensal::Side::below, .takes = surface::Takes::keys, .width = 90, .height = 120});
    expect(fatal(until<surface::State>(notes, [](const surface::State& s) { return s.surface == 2 && (s.flags & is::seen); }).has_value()));
    paints(notes, 3, window(notes, {.surface = 3, .title = "Three", .width = 400, .height = 300}), 0xff00ff00, 3);
    expect(one->desktop->place(notes.window(1)->id, {100, 100, 400, 326}) && one->desktop->place(notes.window(3)->id, {700, 100, 400, 326}));
    one->desktop->focus(notes.window(1)->id);
    expect(fatal(notes.at(2).has_value())) << "the menu is there";
    one->desktop->points(800, 300), one->desktop->presses(button::left, true), one->desktop->presses(button::left, false);
    expect(until<provider::Gone>(notes, [](const provider::Gone& g) { return g.number == 2; }).has_value());
    const auto press = until<surface::Pointer>(notes, [](const surface::Pointer& p) { return p.does == surface::Does::presses; });
    expect(press && press->surface == 3 && notes.window(3)->focused);
}};

UTest Desktop__WhatTheDesktopSaysItselfIsOutOfEverybodysReach{"Desktop.WhatTheDesktopSaysItselfIsOutOfEverybodysReach", tag{"desktop"}, [] {
    using What = odesk::Said::What;
    const auto one = room();
    auto&      desktop = *one->desktop;
    Desk       notes{one, {.name = "notes", .actor = "agent:ada", .confined = {}}};
    paints(notes, 1, window(notes, {.surface = 1, .title = "Notes", .width = 400, .height = 300}), 0xffff0000, 1);
    expect(desktop.facts().trusted == Rect{}) << "where no agent works there is nothing to say";
    desktop.trusted({.questions = {}, .agents = 1});
    const auto strip = desktop.facts().trusted;
    expect(strip.x == 0 && strip.y == 0 && strip.width > 40 && strip.height == 30);
    const auto press = [&](double x, double y) {
        const auto own = one->own();
        one->person.points(own, x, y), one->person.presses(own, button::left, true), one->person.presses(own, button::left, false);
    };
    const auto heard = [&]() -> std::vector<odesk::Said> {
        std::vector<odesk::Said> all;
        sooner([&] { return !(all = desktop.said()).empty(); });
        return all;
    };
    press(10, 15);
    expect(heard() == std::vector{odesk::Said{.what = What::stop}});
    desktop.trusted({.questions = {}, .agents = 1, .stopped = true});
    press(10, 15);
    expect(heard() == std::vector{odesk::Said{.what = What::go_on}});

    // A question: its no and its yes, found by where the card is drawn.
    desktop.trusted({.questions = {{.number = 7, .who = "ada", .what = "Close the window \"Notes\", which has words nobody kept", .why = "it cannot be taken back", .choices = {}}}, .agents = 1});
    const auto shown = desktop.picture();
    const auto at = [&](int x, int y) { return shown.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(shown.width) + static_cast<std::size_t>(x)]; };
    int x = 0, y = 0;                                                       // the last pixel of the colour only its yes has
    for (int row = 0; row < shown.height; ++row)
        for (int column = 0; column < 400; ++column)
            if (at(column, row) == 0xff2563eb) x = column, y = row;
    expect(fatal(x > 300 && y > 60)) << std::format("{} {}", x, y);
    // One who comes by a program's hand presses nothing, nor does a person who could not have read it yet.
    press(x - 8, y - 4);
    std::this_thread::sleep_for(600ms);
    desktop.points(x - 8, y - 4), desktop.presses(button::left, true), desktop.presses(button::left, false);
    one->person.presses(one->own(), button::left, true), one->person.presses(one->own(), button::left, false);
    std::this_thread::sleep_for(100ms);
    expect(desktop.said().empty());
    press(x - 8, y - 4);
    expect(heard() == std::vector{odesk::Said{.what = What::answer, .question = 7, .choice = 1}});
    // Nobody beneath was told of any of it, and the colours an interface gives do not change it.
    const auto before = desktop.picture(Rect{24, 54, 340, 40}).pixels;
    desktop.style({.ground = 0xff000000, .space = 0xff000000, .title = 0xff000000, .title_focused = 0xff000000, .ink = 0xff000000, .ink_focused = 0xff000000, .edge = 0xff000000, .close = 0xff000000});
    expect(desktop.picture(Rect{24, 54, 340, 40}).pixels == before);
    // Of several choices each is one, and what is long is one beneath another.
    desktop.trusted({.questions = {{.number = 8, .who = "ada", .what = "Which?", .why = {}, .choices = {"The first of the two letters that were written", "The second of them"}}}, .agents = 1});
    std::this_thread::sleep_for(600ms);
    const auto card = [&] {
        const auto all = desktop.picture();
        int bottom = 0;
        for (int row = 40; row < all.height; ++row)
            if (all.pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(all.width) + 200] != 0xff000000 && row < 400) bottom = row;
        return bottom;
    }();
    press(200, card - 16 - 15);
    expect(heard() == std::vector{odesk::Said{.what = What::answer, .question = 8, .choice = 1}}) << card;
}};
