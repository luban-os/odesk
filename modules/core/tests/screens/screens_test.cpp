// odesk.core: several screens, each with its own density and pace, side by side: windows go from one to the other, and a screen
// that is unplugged takes nothing with it.
import std;
import mcpplibs.mtest;
import openhal.display.headless;
import openhal.link;
import opensal;
import opensal.surface;
import osal.client;
import osal.server;
import odesk.core;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace display = openhal::display;
namespace provider = openhal::provider;
namespace link = openhal::link;
namespace input = openhal::input;
namespace ev = openhal::input::ev;
using odesk::layout::Rect;

namespace {

bool sooner(auto is_so) {
    for (int i = 0; i < 2000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

// What is beneath, with a cable that can be pulled: a display is told to be gone, and to be there again. And with one that
// never comes to an end of a picture (`stops`), until it goes on.
struct Cable {
    std::mutex                                    mutex;
    std::deque<display::Message>                  told;
    std::map<std::uint32_t, std::vector<display::Message>> kept;    // of each display, what says that it is there
    std::set<std::uint32_t>                       out;
    std::uint32_t                                 stopped { 0 };
    std::vector<display::Message>                 waits;   // what that one was to say of its pictures
    bool                                          names { true };                  // it has pointers by name
    std::map<std::uint32_t, display::Pointer>     pointers;                        // as each display was told last
    std::map<std::uint32_t, std::shared_ptr<link::Shared>> memories;
    std::function<void()>                         woken;

    void pull(std::uint32_t number) {
        {
            const std::lock_guard held{mutex};
            out.insert(number), told.push_back(provider::Gone{number, "unplugged"});
        }
        woken();
    }
    void stops(std::uint32_t number) {
        const std::lock_guard held{mutex};
        stopped = number;
    }
    void goes_on() {
        {
            const std::lock_guard held{mutex};
            stopped = 0, told.append_range(std::exchange(waits, {}));
        }
        woken();
    }
    void tell(std::vector<display::Message> messages) {
        {
            const std::lock_guard held{mutex};
            told.append_range(std::move(messages));
        }
        woken();
    }
    void plug(std::uint32_t number) {
        {
            const std::lock_guard held{mutex};
            out.erase(number);
            told.append_range(kept[number]);
        }
        woken();
    }
};
class Through final : public osal::Stage {
public:
    Through(std::unique_ptr<osal::Stage> beneath, Cable& cable) : beneath_{std::move(beneath)}, cable_{cable} {}
    std::vector<std::string> parts() const override {
        auto all = beneath_->parts();
        if (!cable_.names) std::erase(all, display::part::pointers);
        return all;
    }
    std::uint64_t memory_unit() const override { return beneath_->memory_unit(); }
    bool say(const display::Message& message, std::span<const link::Held> handles) override {
        const std::lock_guard held{cable_.mutex};
        if (const auto* const pointer = std::get_if<display::Pointer>(&message)) cable_.pointers[pointer->display] = *pointer;
        if (const auto* const memory = std::get_if<provider::Memory>(&message))
            if (auto mapped = link::Shared::map(handles[0], memory->bytes, false)) cable_.memories[memory->memory] = *std::move(mapped);
        const bool lost = std::visit([&]<class M>(const M& each) {
            if constexpr (requires { { each.display } -> std::convertible_to<std::uint32_t>; }) return cable_.out.contains(each.display);
            else return false;
        }, message);
        return lost || beneath_->say(message, handles);
    }
    std::optional<display::Message> hear(std::vector<link::Held>& handles) override {
        {
            const std::lock_guard held{cable_.mutex};
            if (!cable_.told.empty()) {
                auto next = std::move(cable_.told.front());
                cable_.told.pop_front();
                return next;
            }
        }
        auto message = beneath_->hear(handles);
        if (!message) return message;
        std::unique_lock held{cable_.mutex};
        if (const auto* const shown = std::get_if<display::Shown>(&*message); shown && shown->display == cable_.stopped) {
            cable_.waits.push_back(*std::move(message));
            held.unlock();
            return hear(handles);
        }
        if (const auto* const there = std::get_if<provider::There>(&*message)) cable_.kept[there->number] = {*message};
        if (const auto* const is = std::get_if<display::Display>(&*message)) cable_.kept[is->display].push_back(*message);
        return message;
    }
    bool over() const override { return beneath_->over(); }

private:
    std::unique_ptr<osal::Stage> beneath_;
    Cable&                       cable_;
};

// A desktop upon two screens: 1280x800 at sixty pictures a second, and beside it 1920x1200 at twice the density and the pace.
struct Desk {
    display::Headless               beneath{{.displays = {{"left", {{1280, 800, 60'000}}, 120}, {"right", {{1920, 1200, 120'000}}, 240}}}};
    Cable                           cable;
    std::jthread                    serves;
    std::unique_ptr<odesk::Desktop> desktop;
    std::jthread                    turns;

    explicit Desk(odesk::layout::Rule rule = odesk::layout::Rule::stack, bool names = true) {
        cable.names = names;
        odesk::layout::Options layout;
        layout.rule = rule;
        auto made = odesk::Desktop::upon([this](std::function<void()> woken) -> std::expected<std::unique_ptr<osal::Stage>, std::string> {
            auto ends = link::End::pair();
            if (!ends) return std::unexpected(ends.error());
            serves = std::jthread{[this, end = std::move(ends->second)]() mutable { display::serve(std::move(end), beneath); }};
            cable.woken = woken;
            auto stage = osal::provided_by({std::move(ends->first), nullptr})(std::move(woken));
            if (!stage) return stage;
            return std::make_unique<Through>(*std::move(stage), cable);
        }, {.layout = layout, .pace = 1ms});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        desktop = *std::move(made);
        turns = std::jthread{[this](std::stop_token ends) {
            while (!ends.stop_requested() && desktop->turn(100ms)) {}
        }};
        expect(fatal(sooner([&] { return desktop->facts().screens.size() == 2; }))) << "both are there";
    }
    ~Desk() {
        turns.request_stop();
        desktop->wake();
        turns.join();
    }
    std::uint32_t left() const { return desktop->facts().screens.at(0).number; }
    std::uint32_t right() const { return desktop->facts().screens.at(1).number; }
    // The pointer one of them shows: its name, or what is drawn at its top left with how large it is, or nothing.
    std::string pointer(std::uint32_t screen) {
        const std::lock_guard held{cable.mutex};
        const auto& now = cable.pointers[screen];
        if (!now.memory) return now.name;
        std::uint32_t first = 0;
        std::memcpy(&first, cable.memories.at(now.memory)->bytes().data() + now.offset, 4);
        return std::format("{:x} {}x{} at {},{}", first, now.width, now.height, now.hot_x, now.hot_y);
    }
    // What is seen upon one of them, at a place of its own logical pixels.
    std::uint32_t colour(std::uint32_t screen, double x, double y) const {
        const auto seen = beneath.sees(screen);
        const auto scale = seen ? seen->height / (screen == left() ? 800.0 : 600.0) : 1.0;
        return seen ? seen->pixels[static_cast<std::size_t>(y * scale) * seen->width + static_cast<std::size_t>(x * scale)] : 0u;
    }
};

// A program that draws as often as it is let: all of one colour.
struct Program {
    std::shared_ptr<osal::client::Surfaces> to;
    std::unique_ptr<osal::client::Window>   window;
    odesk::Desktop&                         desktop;
    std::string                             title;
    std::atomic<int>                        shown { 0 }, presses { 0 };
    std::atomic<std::uint32_t>              density { 0 }, refresh { 0 };
    std::jthread                            runs;

    Program(odesk::Desktop& of, std::string name, std::uint32_t colour) : desktop{of}, title{std::move(name)} {
        auto ends = link::End::pair();
        expect(fatal(ends.has_value()));
        desktop.admit(std::move(ends->second), {.name = title});
        auto met = osal::client::Surfaces::at({std::move(ends->first), nullptr});
        expect(fatal(met.has_value()));
        to = *std::move(met);
        window = std::make_unique<osal::client::Window>(to, opensal::surface::Open{.title = title, .width = 400, .height = 300});
        runs = std::jthread([this, colour](std::stop_token ends) {
            while (!ends.stop_requested() && !to->over()) {
                std::vector<link::Held> handles;
                if (const auto message = to->wait(20ms, &handles)) {
                    window->hear(*message);
                    shown += std::holds_alternative<opensal::surface::Shown>(*message);
                    if (const auto* p = std::get_if<opensal::surface::Pointer>(&*message)) presses += p->does == opensal::surface::Does::presses;
                    density = window->state().density, refresh = window->state().refresh;
                }
                if (window->ready())
                    if (const auto canvas = window->next()) {
                        for (std::uint32_t y = 0; y < canvas->height; ++y) std::fill_n(canvas->row(y), canvas->width, colour);
                        window->show();
                    }
            }
        });
        expect(fatal(sooner([&] { return facts().frames > 0; }))) << title;
    }
    odesk::Facts::Window facts() const {
        for (const auto& w : desktop.facts().windows)
            if (w.title == title) return w;
        return {};
    }
    bool lies(const Rect& at) const {
        return sooner([&] { const auto now = facts().at; return std::abs(now.x - at.x) < 1 && std::abs(now.y - at.y) < 1 && std::abs(now.width - at.width) < 1 && std::abs(now.height - at.height) < 1; });
    }
};

std::string said(const Program& of) {
    const auto w = of.facts();
    return std::format("{}: workspace {}, screen {}, {} {} {} {}; ", w.title, w.workspace, w.screen, w.at.x, w.at.y, w.at.width, w.at.height);
}

constexpr std::uint32_t kRed = 0xffff0000, kGreen = 0xff00ff00;

}  // namespace

UTest Screens__EachHasItsOwnDensityAndPace{"Screens.EachHasItsOwnDensityAndPace", tag{"screens"}, [] {
    Desk       desk;
    const auto facts = desk.desktop->facts();
    expect(facts.screens[0].at == Rect{0, 0, 1280, 800} && facts.screens[1].at == Rect{1280, 0, 960, 600}) << "side by side, by their logical pixels";
    expect(facts.screens[1].density == 2 && facts.screens[1].refresh == 120 && facts.screens[0].name == "left" && facts.screens[0].workspace != facts.screens[1].workspace);
    Program one{*desk.desktop, "one", kRed}, two{*desk.desktop, "two", kGreen};
    expect(one.facts().screen == desk.left() && two.facts().screen == desk.left()) << "a window opens where the person is";
    expect(desk.desktop->place(one.facts().id, {100, 100, 400, 326}) && desk.desktop->place(two.facts().id, {1280 + 100, 50, 400, 326}));
    expect(two.lies({1380, 50, 400, 326}) && two.facts().screen == desk.right() && two.facts().workspace == facts.screens[1].workspace) << two.facts().at.x;
    expect(sooner([&] { return two.density == 240 && two.refresh == 120'000 && one.density == 120 && one.refresh == 60'000; })) << two.density.load() << " " << two.refresh.load();
    expect(sooner([&] { return desk.colour(desk.left(), 300, 300) == kRed && desk.colour(desk.right(), 300, 200) == kGreen; }));
    expect(desk.colour(desk.left(), 1000, 300) != kGreen);
    // Each is shown at its own pace: the one that takes however long over a picture holds up nothing of the other's.
    const auto alone = [&](std::uint32_t stopped, const Program& of_it, const Program& other) {
        desk.cable.stops(stopped);
        const int was = of_it.shown, from = other.shown;
        expect(sooner([&] { return other.shown >= from + 60; })) << other.title << " " << other.shown - from;
        expect(of_it.shown <= was + 1) << of_it.title << " " << of_it.shown - was;    // one may have been told already
        desk.cable.goes_on();
        expect(sooner([&] { return of_it.shown >= was + 10; })) << of_it.title << " goes on";
    };
    alone(desk.left(), one, two), alone(desk.right(), two, one);
    // … and none sooner than its screen has a next picture. (How many there are is this machine's: `Cost`.)
    const int  of_one = one.shown, of_two = two.shown;
    const auto from = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(1s);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    const double at_one = (one.shown - of_one) / seconds, at_two = (two.shown - of_two) / seconds;
    std::println("      {:.1f} and {:.1f} a second", at_one, at_two);
    expect(at_one < 66) << at_one;
    expect(at_two < 126) << at_two;
}};

UTest Screens__ThePointerIsWhatIsBeneathIt{"Screens.ThePointerIsWhatIsBeneathIt", tag{"screens"}, [] {
    for (const bool names : {true, false}) {
        Desk    desk{odesk::layout::Rule::stack, names};
        Program one{*desk.desktop, "one", kRed};
        auto&   d = *desk.desktop;
        const auto is = [&](std::uint32_t screen, std::string_view what, std::source_location at = std::source_location::current()) {
            expect(sooner([&] { return desk.pointer(screen) == what; }), at) << (names ? "" : "no names: ") << desk.pointer(screen) << " and not " << what;
        };
        // Where what is beneath has none by name, one is drawn, larger upon the denser screen.
        const std::string arrow = names ? "default" : "ff000000 20x20 at 0,0", none;
        expect(d.place(one.facts().id, {100, 100, 400, 326}) && one.lies({100, 100, 400, 326}));
        d.points(300, 300), is(desk.left(), arrow);
        const auto says = [&](opensal::surface::Cursor cursor) { cursor.surface = one.window->number(), one.to->say(cursor); };
        says({.name = "text"}), is(desk.left(), names ? "text" : "ff000000 20x20 at 3,8");
        says({.name = "none"}), is(desk.left(), none);
        // One that its program drew, as it drew it, and the next one drawn in the same place.
        auto memory = link::Shared::make(link::Shared::unit());
        expect(fatal(memory.has_value()));
        std::ranges::fill(std::span(reinterpret_cast<std::uint32_t*>((*memory)->bytes().data()), 32 * 24), 0xff112233u);
        one.to->say(provider::Memory{77, (*memory)->bytes().size()}, std::span(&(*memory)->file(), 1));
        says({.memory = 77, .width = 32, .height = 24, .hot_x = 5, .hot_y = 6}), is(desk.left(), "ff112233 32x24 at 5,6");
        std::ranges::fill(std::span(reinterpret_cast<std::uint32_t*>((*memory)->bytes().data()), 16 * 16), 0xff445566u);
        says({.memory = 77, .width = 16, .height = 16, .hot_x = 1, .hot_y = 1}), is(desk.left(), "ff445566 16x16 at 1,1");
        // Beside its window it is the desktop's again, and upon an edge says what a hand there does.
        d.points(900, 600), is(desk.left(), arrow);
        if (names) {
            d.points(499, 250), is(desk.left(), "ew-resize");
            d.points(499, 425), is(desk.left(), "nwse-resize");
            d.points(300, 112), is(desk.left(), "default");
            d.presses(opensal::button::left, true), d.points(320, 130), is(desk.left(), "grabbing");
            d.presses(opensal::button::left, false), is(desk.left(), "default");
        }
        // The screen it leaves has none.
        d.points(1500, 300), is(desk.right(), names ? "default" : "ff000000 40x40 at 0,0"), is(desk.left(), none);
    }
}};

UTest Screens__ThePointerIsDrawnAsTheInterfaceHasIt{"Screens.ThePointerIsDrawnAsTheInterfaceHasIt", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    using Picture = odesk::Desktop::PointerPicture;
    const auto picture = [](std::string name, std::uint32_t side, std::uint32_t colour) { return Picture{std::move(name), side, side, 2, 3, std::vector<std::uint32_t>(std::size_t{side} * side, colour)}; };
    const auto is = [&](std::uint32_t screen, std::string_view what, std::source_location at = std::source_location::current()) { expect(sooner([&] { return desk.pointer(screen) == what; }), at) << desk.pointer(screen) << " and not " << what; };
    expect(d.place(one.facts().id, {100, 100, 400, 326}) && one.lies({100, 100, 400, 326}));
    d.points(300, 300), is(desk.left(), "default");
    const auto before = d.pointer();
    expect(before.name == "default" && !before.pressed && before.screen == desk.left() && before.scale == 1 && before.at.x == 300 && before.at.y == 300);
    // What is given for a name is shown at once where that is the pointer; one with none stays the system's.
    std::vector<Picture> all;
    all.push_back(picture("default", 24, 0xff101010)), all.push_back(picture("ew-resize", 24, 0xff202020));
    expect(d.pointers(1, std::move(all), true)), is(desk.left(), "ff101010 24x24 at 2,3");
    all.clear(), all.push_back(picture("default", 48, 0xff303030));
    expect(d.pointers(2, std::move(all), false));
    d.points(499, 250), is(desk.left(), "ff202020 24x24 at 2,3");
    d.points(499, 425), is(desk.left(), "nwse-resize");
    // The next picture of a motion takes the place of the one before.
    d.points(300, 300);
    for (std::uint32_t n = 1; n < 6; ++n) all.clear(), all.push_back(picture("default", 24, 0xff000000 | n)), expect(d.pointers(1, std::move(all), false)), is(desk.left(), std::format("ff{:06x} 24x24 at 2,3", n));
    d.presses(opensal::button::left, true), expect(d.pointer().pressed && d.pointer().version > before.version), d.presses(opensal::button::left, false), expect(!d.pointer().pressed);
    // One that draws the way from one to another is waited for a little, and no longer.
    all.clear(), all.push_back(picture("default", 24, 0xff101010)), all.push_back(picture("nwse-resize", 24, 0xff404040));
    expect(d.pointers(1, std::move(all), false, true)), is(desk.left(), "ff101010 24x24 at 2,3");
    const auto turned = std::chrono::steady_clock::now();
    d.points(499, 425);
    const auto still = desk.pointer(desk.left());
    expect(still == "ff101010 24x24 at 2,3" || std::chrono::steady_clock::now() - turned > 16ms) << still << " before the sixtieth of a second is over";
    is(desk.left(), "ff404040 24x24 at 2,3");
    d.points(300, 300), is(desk.left(), "ff101010 24x24 at 2,3");
    d.points(499, 425);
    all.clear(), all.push_back(picture("nwse-resize", 24, 0xff414141)), d.pointers(1, std::move(all), false, true), is(desk.left(), "ff414141 24x24 at 2,3");
    d.points(300, 300), is(desk.left(), "ff101010 24x24 at 2,3");
    // Shaken, it is sought: the hand goes on until it is, for how fast it comes to be told of is this machine's. A moment
    // after it is no more.
    int turns = 0;
    expect(sooner([&] { return d.points(++turns % 2 ? 460 : 200, 300), d.pointer().sought; })) << turns << " turns";
    expect(sooner([&] { return !d.pointer().sought; }));
    d.points(300, 300);
    // Upon the denser screen, that one's.
    d.points(1500, 300), is(desk.right(), "ff303030 48x48 at 2,3"), is(desk.left(), "");
    expect(d.pointer().screen == desk.right() && d.pointer().scale == 2);
    // What a program drew stays its own; none of a wrong size is taken; and with none given it is the system's again.
    all.clear(), all.push_back({"default", 300, 1, 0, 0, std::vector<std::uint32_t>(300)});
    expect(!d.pointers(1, std::move(all), true));
    all.clear(), all.push_back({"default", 2, 2, 2, 0, std::vector<std::uint32_t>(4)});
    expect(!d.pointers(1, std::move(all), true)) << "its point is within it";
    is(desk.right(), "ff303030 48x48 at 2,3");
    expect(d.pointers(1, {}, true)), is(desk.right(), "default");
}};

UTest Screens__AHandCarriesAWindowOverTheEdge{"Screens.AHandCarriesAWindowOverTheEdge", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    expect(d.place(one.facts().id, {600, 100, 400, 326}) && one.lies({600, 100, 400, 326}));
    d.points(700, 112), d.presses(opensal::button::left, true);
    for (double x = 700; x <= 1500; x += 40) d.points(x, 112 + (x - 700) / 20);
    d.presses(opensal::button::left, false);
    expect(one.lies({1400, 140, 400, 326})) << one.facts().at.x << " " << one.facts().at.y;
    expect(one.facts().screen == desk.right() && one.facts().focused && one.facts().workspace == d.facts().screens[1].workspace);
    expect(sooner([&] { return one.density == 240; }) && sooner([&] { return desk.colour(desk.right(), 300, 300) == kRed; }));
    // Upon that screen its pointer is where the person sees it.
    d.points(1600, 300), d.presses(opensal::button::left, true), d.presses(opensal::button::left, false);
    expect(sooner([&] { return one.presses == 1; }));
    const auto pointed = d.pointed();
    (void)pointed;
    // Back by its title, and larger by its edge, as upon the first.
    const auto at = one.facts().at;
    d.points(at.x + 399, at.y + 325), d.presses(opensal::button::left, true), d.points(at.x + 449, at.y + 375), d.presses(opensal::button::left, false);
    expect(one.lies({1400, 140, 450, 376})) << one.facts().at.width;
    d.points(1500, 152), d.presses(opensal::button::left, true), d.points(1400, 152), d.points(500, 200), d.presses(opensal::button::left, false);
    expect(one.lies({400, 188, 450, 376}) && one.facts().screen == desk.left()) << one.facts().at.x << " " << one.facts().at.y;
    expect(sooner([&] { return one.density == 120; }));
}};

// Where this desktop is windows of another system, a place is told upon the window the pointer is over — and, while a button
// is held, upon the window that holds it, though the place lies outside that one (openhal §6.11).
UTest Screens__AHandCarriesAWindowFromOneWindowIntoAnother{"Screens.AHandCarriesAWindowFromOneWindowIntoAnother", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    expect(d.place(one.facts().id, {1380, 100, 400, 326}) && one.lies({1380, 100, 400, 326}));
    // A place of the whole desktop, as the window `by` would say it: the left one has 1280x800 pixels at 0,0, the right one
    // 1920x1200 at 1280,0 at twice the density.
    const auto at = [&](std::uint32_t by, double x, double y) {
        const bool left = by == desk.left();
        const auto px = left ? x : (x - 1280) * 2, py = left ? y : y * 2;
        const auto axis = [](double pixel, int of) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(pixel * 32767 / (of - 1)))); };
        desk.beneath.points(by, axis(px, left ? 1280 : 1920), axis(py, left ? 800 : 1200));
    };
    const auto button = [&](std::uint32_t by, bool down) { desk.beneath.presses(by, {{ev::key, ev::left, down ? 1 : 0}}); };
    // By its title, out of the right window to its left: every place is the right one's, less than nothing across it.
    at(desk.right(), 1480, 112), button(desk.right(), true);
    for (const double x : {1400.0, 1200.0, 900.0, 500.0}) at(desk.right(), x, 112 + (1480 - x) / 10);
    button(desk.right(), false);
    expect(one.lies({400, 198, 400, 326})) << said(one);
    expect(one.facts().screen == desk.left()) << one.facts().screen;
    // And back, out of the left window to its right: more than the whole of it across.
    at(desk.left(), 500, 210), button(desk.left(), true);
    for (const double x : {900.0, 1200.0, 1400.0, 1480.0}) at(desk.left(), x, 210 - (x - 500) / 10);
    button(desk.left(), false);
    expect(one.lies({1380, 100, 400, 326})) << said(one);
    expect(one.facts().screen == desk.right()) << one.facts().screen;
}};

UTest Screens__ADragUponTheOtherScreenIsArrangedThere{"Screens.ADragUponTheOtherScreenIsArrangedThere", tag{"screens"}, [] {
    Desk    desk{odesk::layout::Rule::tile};
    Program one{*desk.desktop, "one", kRed}, two{*desk.desktop, "two", kGreen};
    auto&   d = *desk.desktop;
    expect(d.move_to(two.facts().id, d.facts().screens[1].workspace));
    expect(sooner([&] { return two.facts().screen == desk.right(); })) << "a workspace that another screen shows";
    expect(two.lies({1280, 0, 960, 600}) || two.facts().at.width > 900) << two.facts().at.width << " fills that screen, and not the first's size";
    // Its title is another: it stays as large as it was.
    const auto large = one.facts().at;
    one.to->say(opensal::surface::Title{.surface = one.window->number(), .title = "one, changed"});
    std::this_thread::sleep_for(100ms);
    one.title = "one, changed";
    expect(one.facts().at == large && !one.facts().maximized) << said(one);
    // The other one is let go beside it: the two share that screen.
    const auto from = one.facts().at;
    d.points(from.x + from.width / 2, from.y + 10), d.presses(opensal::button::left, true), d.points(1300, 200), d.points(1290, 300), d.presses(opensal::button::left, false);
    expect(sooner([&] { return one.facts().screen == desk.right() && one.facts().at.width < 600 && two.facts().at.width < 600; })) << said(one) << said(two);
    expect(one.facts().at.x >= 1280 && std::abs(one.facts().at.x - two.facts().at.x) > 300);
    // A workspace comes up on a screen; the one that had it takes what that showed.
    const auto before = d.facts().screens;
    expect(d.show(before[1].workspace));
    const auto after = d.facts().screens;
    expect(after[0].workspace == before[1].workspace && after[1].workspace == before[0].workspace);
    expect(sooner([&] { return one.facts().screen == desk.left() && two.facts().screen == desk.left(); }));
    expect(d.show(4, desk.right()) && d.facts().screens[1].workspace == 4 && d.facts().screens[0].workspace == after[0].workspace);
    expect(!d.show(1, 9999)) << "there is no such screen";
}};

UTest Screens__WhatAWorkspaceArrangesStaysUponItsScreen{"Screens.WhatAWorkspaceArrangesStaysUponItsScreen", tag{"screens"}, [] {
    Desk    desk{odesk::layout::Rule::tile};
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    expect(d.show(d.facts().screens[1].workspace, desk.right()));
    std::vector<std::unique_ptr<Program>> beside;
    // More than fit beside one another upon the second: the row of them goes on past its left edge, where the first one lies.
    for (int n = 0; n < 4; ++n) {
        beside.push_back(std::make_unique<Program>(d, std::format("beside {}", n), kGreen));
        expect(d.move_to(beside.back()->facts().id, d.facts().screens[1].workspace) && d.focus(beside.back()->facts().id));
    }
    const auto over_the_edge = [&] { return std::ranges::any_of(beside, [](const auto& each) { const auto at = each->facts().at; return at.x < 1280 && at.x + at.width > 1280; }); };
    expect(sooner(over_the_edge)) << said(*beside[0]) << said(*beside[1]) << said(*beside[2]) << said(*beside[3]);
    expect(sooner([&] { return desk.colour(desk.right(), 500, 300) == kGreen && desk.colour(desk.left(), 1270, 300) == kRed; })) << std::format("{:x}", desk.colour(desk.left(), 1270, 300));
    d.points(1270, 300), d.presses(opensal::button::left, true), d.presses(opensal::button::left, false);
    expect(sooner([&] { return one.presses == 1; })) << "and what is pressed there is the first screen's own";
    // The line of what the desktop says itself is no window's.
    expect(std::ranges::all_of(beside, [](const auto& each) { return each->facts().at.y >= 30; })) << said(*beside[3]);
}};

UTest Screens__AnAgentsPointerIsSeenUponEither{"Screens.AnAgentsPointerIsSeenUponEither", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    expect(d.place(one.facts().id, {1380, 50, 400, 326}) && one.lies({1380, 50, 400, 326}));
    expect(d.act({.who = "agent:ada", .window = one.facts().id, .steps = {odesk::Act::Point{100, 100}}}) != 0);
    // White within a dark edge, and a name beneath.
    expect(fatal(sooner([&] { return d.facts().participants.size() == 1 && d.facts().participants[0].acts == 1; })));
    const auto tip = d.facts().participants[0];
    expect(sooner([&] { return desk.colour(desk.right(), tip.x - 1280 + 3, tip.y + 8) == 0xffffffff; })) << std::format("{} {} {:x}", tip.x, tip.y, desk.colour(desk.right(), tip.x - 1277, tip.y + 8));
    expect(desk.colour(desk.right(), tip.x - 1280 + 12, tip.y + 22) != kRed) << "whose it is";
    const auto picture = d.picture(Rect{1280, 0, 960, 600});
    expect(picture.pixels[static_cast<std::size_t>((tip.y + 8) * 2) * static_cast<std::size_t>(picture.width) + static_cast<std::size_t>((tip.x - 1277) * 2)] == 0xffffffff) << "as in a picture of it";
    // It is at a place in its window, and goes along with that: to the other screen, too.
    expect(d.place(one.facts().id, {200, 80, 400, 326}));
    expect(sooner([&] { return desk.colour(desk.left(), 200 + 100 + 3, 80 + (tip.y - 50) + 8) == 0xffffffff; })) << std::format("{:x}", desk.colour(desk.left(), 303, tip.y + 38));
    const auto now = d.facts().participants[0];
    expect(std::abs(now.x - 300) < 1 && std::abs(now.y - tip.y - 30) < 1 && now.window == one.facts().id) << now.x << " " << now.y;
    // The person stops them, and it is gone.
    d.trusted({.stopped = true});
    expect(sooner([&] { return desk.colour(desk.left(), now.x + 3, now.y + 8) == kRed; }));
}};

UTest Screens__OneThatIsUnpluggedTakesNothingWithIt{"Screens.OneThatIsUnpluggedTakesNothingWithIt", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed}, two{*desk.desktop, "two", kGreen};
    auto&   d = *desk.desktop;
    expect(d.place(one.facts().id, {100, 100, 400, 326}) && d.place(two.facts().id, {1480, 60, 400, 326}) && two.lies({1480, 60, 400, 326}));
    const auto left = desk.left(), right = desk.right();
    const auto workspace = two.facts().workspace;
    d.points(1600, 200);
    desk.cable.pull(right);
    expect(sooner([&] { return d.facts().screens.size() == 1; }));
    expect(two.facts().workspace == workspace && !two.facts().shown && two.facts().screen == 0) << "its window is in its workspace, a key away";
    expect(d.pointed().x <= 1280) << d.pointed().x;
    expect(d.show(workspace) && sooner([&] { return two.facts().shown && two.facts().screen == left; }));
    expect(sooner([&] { return two.density == 120 && desk.colour(left, two.facts().at.x + 100, two.facts().at.y + 100) == kGreen; }));
    expect(d.show(one.facts().workspace));
    // Back: what it showed comes up there again, where it was.
    desk.cable.plug(right);
    expect(sooner([&] { return d.facts().screens.size() == 2; }));
    expect(d.facts().screens[1].workspace == workspace && two.lies({1480, 60, 400, 326}) && two.facts().screen == right) << two.facts().at.x;
    expect(sooner([&] { return desk.colour(right, 300, 200) == kGreen && two.density == 240; }));
    // The first one goes: the other has the desktop's interface now, and shows what that showed.
    const auto of_first = d.facts().screens[0].workspace;
    desk.cable.pull(left);
    expect(sooner([&] { return d.facts().screens.size() == 1; }));
    expect(d.facts().screens[0].number == right && d.facts().screens[0].at.x == 0 && d.facts().screens[0].workspace == workspace && of_first != workspace);
    expect(two.lies({200, 60, 400, 326})) << two.facts().at.x << " by the places of the one that is first now";
    desk.cable.plug(left);
    expect(sooner([&] { return d.facts().screens.size() == 2; }));
    expect(d.facts().screens[1].number == left && d.facts().screens[1].workspace == of_first && one.lies({960 + 100, 100, 400, 326})) << one.facts().at.x;
}};

UTest Screens__TheyLieWhereThePersonPutThem{"Screens.TheyLieWhereThePersonPutThem", tag{"screens"}, [] {
    Desk       desk;
    Program    one{*desk.desktop, "one", kRed};
    auto&      d = *desk.desktop;
    const auto left = desk.left(), right = desk.right();
    const auto place = [&](std::uint32_t number) {
        const auto all = d.facts().screens;
        return std::ranges::find(all, number, &odesk::Facts::Screen::number)->at;
    };
    expect(d.place(one.facts().id, {1480, 60, 400, 326}) && one.lies({1480, 60, 400, 326}));
    // To the other side, a little below: a window goes with its screen, and a pointer from one to the other where they touch.
    expect(d.put_screen(right, odesk::layout::Point{-960, 100}));
    expect(place(right) == Rect{-960, 100, 960, 600} && one.lies({-760, 160, 400, 326})) << place(right).x << " " << one.facts().at.x;
    d.points(-700, 172), d.presses(opensal::button::left, true), d.points(-500, 172), d.points(100, 112), d.presses(opensal::button::left, false);
    expect(one.lies({40, 100, 400, 326}) && one.facts().screen == left) << one.facts().at.x << " " << one.facts().at.y;
    // Over the other, or far away: it goes no further than so that they touch.
    expect(d.put_screen(right, odesk::layout::Point{1000, 300}) && place(right) == Rect{1280, 300, 960, 600}) << place(right).x << " " << place(right).y;
    expect(d.put_screen(right, odesk::layout::Point{200, 5000}) && place(right) == Rect{200, 800, 960, 600}) << place(right).x << " " << place(right).y;
    // The first is another: places are from its top left, and each shows what it showed.
    const auto before = d.facts().screens;
    expect(d.put_screen(right, std::nullopt, true));
    const auto after = d.facts().screens;
    expect(after[0].number == right && after[0].at == Rect{0, 0, 960, 600} && after[1].at == Rect{-200, -800, 1280, 800}) << after[1].at.x << " " << after[1].at.y;
    expect(after[0].workspace == before[1].workspace && after[1].workspace == before[0].workspace);
    expect(one.lies({40 - 200, 100 - 800, 400, 326}) && one.facts().screen == left);
    // Pulled and put in again it is the first again, and lies where it lay.
    desk.cable.pull(right);
    expect(sooner([&] { return d.facts().screens.size() == 1; }));
    desk.cable.plug(right);
    expect(sooner([&] { return d.facts().screens.size() == 2; }) && d.facts().screens[0].number == right && d.facts().screens[1].at == Rect{-200, -800, 1280, 800}) << d.facts().screens[1].at.x;
    expect(!d.put_screen(9999, odesk::layout::Point{0, 0}));
}};

// Upon screens of the machine's own each mouse is a pointer: two hands at once, in two windows; what is written goes to one.
UTest Screens__EachMouseIsAPointer{"Screens.EachMouseIsAPointer", tag{"screens"}, [] {
    Desk       desk;
    Program    one{*desk.desktop, "one", kRed}, two{*desk.desktop, "two", kGreen};
    auto&      d = *desk.desktop;
    expect(d.place(one.facts().id, {100, 100, 400, 326}) && d.place(two.facts().id, {600, 100, 400, 326}) && two.lies({600, 100, 400, 326}));
    constexpr std::uint32_t kFirst = 900, kSecond = 901;
    const auto says = [&](std::uint32_t mouse, std::vector<input::Event> events) {
        input::Report report{.device = mouse, .when = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count())};
        for (const auto& each : events) report.events.push_back(each.packed());
        desk.cable.tell({report});
    };
    for (const auto mouse : {kFirst, kSecond}) desk.cable.tell({provider::There{mouse, {.kind = openhal::Kind::Input, .id = std::format("mouse-{}", mouse), .name = {}, .vendor = {}, .traits = {}}}, input::Capabilities{.device = mouse, .kinds = input::kind::pointer}});
    // Both begin in the middle of the first screen, at 640, 400.
    says(kFirst, {{ev::rel, ev::rel_x, -400}, {ev::rel, ev::rel_y, -100}});
    says(kSecond, {{ev::rel, ev::rel_x, 400 + 160}, {ev::rel, ev::rel_y, 0}});
    // Held in the one while the other presses in the other window, twice.
    says(kFirst, {{ev::key, ev::left, 1}});
    says(kSecond, {{ev::key, ev::left, 1}}), says(kSecond, {{ev::key, ev::left, 0}});
    expect(sooner([&] { return one.presses == 1 && two.presses == 1; })) << one.presses.load() << " " << two.presses.load();
    says(kFirst, {{ev::rel, ev::rel_x, 30}, {ev::rel, ev::rel_y, 30}});
    says(kSecond, {{ev::key, ev::left, 1}}), says(kSecond, {{ev::key, ev::left, 0}}), says(kFirst, {{ev::key, ev::left, 0}});
    expect(sooner([&] { return two.presses == 2; }) && one.presses == 1);
    expect(d.pointed().typed_to == two.facts().id && d.facts().participants.empty()) << "the one pressed upon last is typed to, and where a person points is no fact";
    // The second is drawn, where it is: its tip at 800, 300 of the second window, white within a dark edge.
    const auto white = [&](std::uint32_t screen, double x, double y) { return sooner([&] { return desk.colour(screen, x, y) == 0xffffffff; }); };
    expect(white(desk.left(), 800 + 3, 300 + 8)) << std::format("{:x}", desk.colour(desk.left(), 803, 308));
    // It carries a window over to the other screen while the first one rests.
    says(kSecond, {{ev::rel, ev::rel_x, 0}, {ev::rel, ev::rel_y, -188}}), says(kSecond, {{ev::key, ev::left, 1}});
    says(kSecond, {{ev::rel, ev::rel_x, 300}, {ev::rel, ev::rel_y, 0}}), says(kSecond, {{ev::rel, ev::rel_x, 600}, {ev::rel, ev::rel_y, 0}}), says(kSecond, {{ev::key, ev::left, 0}});
    expect(sooner([&] { return two.facts().screen == desk.right(); })) << two.facts().at.x;
    expect(sooner([&] { return desk.colour(desk.left(), 803, 308) != 0xffffffff; })) << "and leaves nothing behind";
    // Pulled out, its arrow is gone.
    expect(white(desk.right(), 420 + 3, 112 + 8));
    desk.cable.tell({provider::Gone{kSecond, "unplugged"}});
    expect(sooner([&] { return desk.colour(desk.right(), 423, 120) != 0xffffffff; }));
}};

UTest Screens__ThePlaneGoesOnFromOneToTheNext{"Screens.ThePlaneGoesOnFromOneToTheNext", tag{"screens"}, [] {
    Desk    desk;
    Program one{*desk.desktop, "one", kRed};
    auto&   d = *desk.desktop;
    expect(d.move_to(one.facts().id, 0) && (d.step_back(true), d.look({.at = {0, 0}, .zoom = 1})));
    const auto id = one.facts().id;
    // Free upon the plane, across the edge between the two: each draws its part, at its own density.
    expect(d.place(id, {1180, 100, 400, 326}) && one.lies({1180, 100, 400, 326})) << one.facts().at.x;
    expect(sooner([&] { return desk.colour(desk.left(), 1230, 300) == kRed && desk.colour(desk.right(), 50, 300) == kRed; })) << std::format("{:x} {:x}", desk.colour(desk.left(), 1230, 300), desk.colour(desk.right(), 50, 300));
    expect(desk.colour(desk.right(), 310, 300) != kRed && one.facts().screen == desk.right()) << "it is drawn for the one that has the most of it";
    // Pressed upon either part it is one window.
    for (const double x : {1230.0, 1400.0}) d.points(x, 300), d.presses(opensal::button::left, true), d.presses(opensal::button::left, false);
    expect(sooner([&] { return one.presses == 2; })) << one.presses.load();
    const auto picture = d.picture(one.facts().at, id);
    expect(picture.width > 700 && std::ranges::count(picture.pixels, kRed) > static_cast<std::ptrdiff_t>(picture.pixels.size() * 8 / 10)) << picture.width;
}};

UTest Screens__WhatTheDesktopAsksIsAnsweredAtEither{"Screens.WhatTheDesktopAsksIsAnsweredAtEither", tag{"screens"}, [] {
    Desk       desk;
    auto&      d = *desk.desktop;
    const auto before = desk.beneath.sees(desk.right());
    d.trusted({.questions = {{.number = 7, .who = "ada", .what = "Close it?", .why = "it is done"}}, .agents = 1});
    // The card is seen on both; the person presses its yes upon the second, by their own pointer.
    expect(sooner([&] { const auto now = desk.beneath.sees(desk.right()); return now && before && now->pixels != before->pixels; }));
    std::this_thread::sleep_for(600ms);
    std::vector<odesk::Said> said;
    const auto               seen = desk.beneath.sees(desk.right());
    expect(fatal(seen.has_value()));
    // Where a button is, is the core's to know: the lower part of the card is gone through.
    for (std::uint32_t y = 60; y < 600 && said.empty(); y += 12)
        for (std::uint32_t x = 20; x < 1000 && said.empty(); x += 40) {
            desk.beneath.points(desk.right(), x * 32767 / seen->width, y * 32767 / seen->height);
            desk.beneath.presses(desk.right(), {{ev::key, ev::left, 1}}), desk.beneath.presses(desk.right(), {{ev::key, ev::left, 0}});
            std::this_thread::sleep_for(2ms);
            for (const auto& each : d.said())
                if (each.what == odesk::Said::What::answer) said.push_back(each);
        }
    expect(!said.empty() && said.front().question == 7);
    // An agent works upon the second screen as upon the first.
    d.trusted({});
    Program    one{d, "one", kRed};
    expect(d.place(one.facts().id, {1380, 50, 400, 326}) && one.lies({1380, 50, 400, 326}));
    const auto number = d.act({.who = "agent:ada", .window = one.facts().id, .steps = {odesk::Act::Point{20, 30}, odesk::Act::Press{opensal::button::left}}});
    std::optional<odesk::Acted> came;
    expect(sooner([&] { return (came = d.acted(number)).has_value(); }) && came->why.empty()) << (came ? came->why : "");
    expect(sooner([&] { return one.presses == 1; }));
    const auto ada = d.facts().participants;
    expect(ada.size() == 1 && std::abs(ada[0].x - 1400) < 1 && std::abs(ada[0].y - (50 + 26 + 30)) < 1) << (ada.empty() ? 0 : ada[0].x);
}};
