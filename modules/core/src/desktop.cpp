module odesk.core;

import std;
import cursorkit;
import odesk.participant;
import odesk.picture;
import odesk.trusted;
import openhal.link.talk;
import opensal.keys;
import opensal.surface;
import osal.letters;
import osal.pointers;
import openkal.conn;
import openkal.event;
import openkal.fs;
import openkal.types;

namespace odesk {

using namespace openhal::display;
using openhal::input::Event;
using openhal::provider::Gone;
using osal::link::now;
using osal::link::Held;
using picture::meet;
using picture::none;
namespace link = openhal::link;
namespace provider = openhal::provider;
namespace input = openhal::input;
namespace ev = openhal::input::ev;
namespace dis = openhal::display::is;
namespace keys = opensal::keys;
using participant::Moment;

namespace {

constexpr std::uint32_t kPointer = 0x7fff'fff0;                            // the device every program is told a pointer by
constexpr std::uint32_t kFingers = 0x7fff'fff1, kKeyboard = 0x7fff'fff2;
constexpr double kReach = 6, kLeast = 96;                                  // of an edge, for a hand; the least a hand makes a window
constexpr std::uint64_t kRests = 400'000'000;                              // a finger that stays so long upon a title picks its window up (ns)
constexpr double kGlides = 0.4;                                            // a strip let go of lands where it would be after so long (seconds)
constexpr std::uint64_t kPresses = 2'000'000'000, kWrites = 10'000'000'000;    // a program is the person's for so long after they pressed, or wrote, there (ns)
constexpr std::uint64_t kStays = 300'000'000'000;                          // an agent's pointer is there so long after its last act
constexpr std::uint64_t kWants = 1'000'000'000;                            // so long an agent's hand waits for a program to want text
constexpr std::uint32_t kNothing = 0xff000000, kDrop = 0x60305080;
constexpr std::uint32_t kMostPointer = 256;                                // the side of one that is drawn
constexpr std::chrono::microseconds kPointerWaits { 16'667 };              // so long the way from one to another may begin later

using Message = openhal::display::Message;

// Where a pointer is, or a keyboard goes to: a surface of a program.
struct Upon {
    std::uint64_t program { 0 };
    std::uint32_t display { 0 };
    bool operator==(const Upon&) const = default;
    explicit operator bool() const { return program != 0; }
};
struct Participant;

// One of the screens: where it lies among them, and the picture it shows, at its own pace.
struct Screen {
    std::uint32_t        number { 0 }, density { kDensity }, refresh { 0 };
    std::string          id, name;                                         // by which it is known again; and for a person
    std::int32_t         width { 0 }, height { 0 };                        // device pixels
    layout::Point        at;                                               // its top left among the screens, logical; the first's is 0, 0
    int                  workspace { 0 };                                  // what it shows in the workspace view; the first shows the current one
    trusted::Panel       strip, card;                                      // what the desktop says itself there
    struct Own { std::uint32_t number { 0 }; std::shared_ptr<link::Shared> memory; std::int32_t width { 0 }; std::vector<Rect> stale; };
    struct Flight { std::uint64_t number { 0 }; std::vector<std::tuple<std::uint64_t, std::uint32_t, std::uint64_t>> of; };
    std::array<Own, 2>    two;
    std::size_t           draws { 0 };
    std::optional<Flight> flight;
    picture::Together     together;
    std::uint64_t         frames { 0 };
    bool                  dirty { false };

    double       scale() const { return density / 120.0; }
    std::int32_t pixels(double logical) const { return static_cast<std::int32_t>(std::lround(logical * scale())); }
    Rect         whole() const { return {0, 0, width, height}; }
    layout::Size size() const { return {width / scale(), height / scale()}; }
    layout::Rect place() const { return {at.x, at.y, size().width, size().height}; }
    // A place among the screens in its pixels, and the other way.
    Rect upon(const layout::Rect& r) const {
        const auto left = pixels(r.x - at.x), top = pixels(r.y - at.y);
        return {left, top, pixels(r.x - at.x + r.width) - left, pixels(r.y - at.y + r.height) - top};
    }
    layout::Rect  among(const Rect& r) const { return {r.x / scale() + at.x, r.y / scale() + at.y, r.width / scale(), r.height / scale()}; }
    layout::Point among(std::int32_t x, std::int32_t y) const { return {x / scale() + at.x, y / scale() + at.y}; }
    // A pixel of another's as one of its own, which may lie beyond its edge.
    std::pair<std::int32_t, std::int32_t> of(const Screen& other, std::int32_t x, std::int32_t y) const {
        if (&other == this) return {x, y};
        const auto from = other.among(x, y);
        return {pixels(from.x - at.x), pixels(from.y - at.y)};
    }
    Rect of(const Screen& other, const Rect& r) const { return &other == this ? r : upon(other.among(r)); }
};

// A surface of a program: a window of the plane, or what lies beside or upon one.
// A pointer that is drawn: by its program, or by the desktop where what is beneath has none by name.
struct PointerDrawn {
    std::uint64_t              number { 0 };                               // each is another
    std::uint32_t              width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 };
    std::vector<std::uint32_t> pixels;
};

struct Shape {
    std::uint32_t display { 0 }, of { 0 }, flags { 0 };
    As            as { As::window };
    bool          framed { true }, holds { false };
    Typing        typing;
    WindowId      window { 0 };                                            // the plane's number of it; 0: it is of a window
    enum class Layer : std::uint8_t { windows, ground, over } layer { Layer::windows };    // the interface's own two
    std::string   title;
    std::uint32_t logical_width { 0 }, logical_height { 0 };               // of what it draws, as asked for
    std::int32_t  x { 0 }, y { 0 };                                        // of one that lies upon another: from its top left, device pixels
    // As last laid.
    Screen*       on { nullptr };                                          // the screen it is drawn for: the one that has the most of it
    Rect          around, at;                                              // with its title; what it draws: device pixels of that screen
    layout::Rect  place;                                                   // of a window, by the facts: where it is on its way to
    double        opacity { 1 };
    bool          seen { false }, shown { false };                         // drawn now; by the facts
    bool          within { false };                                        // drawn upon that screen alone, whatever goes on beyond its edge
    std::uint32_t wide { 0 }, high { 0 };                                  // the size its program was told
    // Its last picture.
    struct Last {
        std::shared_ptr<link::Shared> memory;
        std::uint64_t                 offset { 0 };
        std::uint32_t                 stride { 0 };
        bool                          whole { false };                     // all of it is this picture's, nothing the one's before
    } last;
    picture::Rows                 rows;                                    // read where it is drawn, at its size and opaque
    std::vector<std::uint32_t>    pixels;                                  // else a copy, made when it is first asked for
    std::vector<std::uint8_t>     blocks;                                  // of the copy, where there is something
    std::vector<Rect>             unread;                                  // of the last one, what is not in the copy yet
    std::int32_t                  across { 0 }, down { 0 };
    std::optional<std::uint64_t>  waits;
    std::uint64_t                 frames { 0 };
    std::string                   cursor { "default" };                    // the pointer over it, by its name; none: there is none
    std::shared_ptr<const PointerDrawn> cursor_drawn;                      // or as the program drew it
    std::vector<std::uint32_t>    areas;                                   // of a border it draws itself, as it told them
    const Participant*            by { nullptr };                          // who used the program when it opened it
};

struct Program {
    std::uint64_t               number { 0 };
    Run                         run;
    std::shared_ptr<link::End>  end;
    std::function<void()>       woken;
    std::deque<std::pair<Message, std::vector<Held>>> out;
    bool                        over { false };                            // its stage is gone
    link::Memories              memories;
    std::vector<Shape>          shapes;                                    // the last is before the others of it
    std::shared_ptr<osal::Readers> readers;                                // who reads what it means
    std::jthread                serves;
    // It knows one pointer and one keyboard. Of whom: the keyboard's; who used it last; and whose act goes on in it.
    Participant                *typist { nullptr }, *used { nullptr }, *at_work { nullptr };
    std::uint64_t               persons_until { 0 };                       // the person is at work in it until then
    std::uint64_t               offered { 0 };                             // the clipboard it was told of last
};

// Which sides of a window go with the hand.
struct Sides { bool left { false }, top { false }, right { false }, bottom { false }; bool any() const { return left || top || right || bottom; } };

struct Hand {                                                              // a window held by its title or by an edge, or (0) the plane
    WindowId            window { 0 };
    double              x { 0 }, y { 0 };                                  // where it was taken hold of
    Sides               sides {};
    layout::Rect        from {};                                           // where it was
    std::optional<layout::DragSession> session;
    Screen*             on { nullptr };                                    // whose workspace it was picked up from
    // Of a finger: since when it is there, and how fast the strip of windows goes along with it (pixels a second).
    std::optional<std::uint64_t> finger;
    std::uint64_t       last { 0 };
    double              speed { 0 };
};

// What somebody copied; program 0: what is beneath has it.
struct Copied { std::uint64_t number { 0 }, program { 0 }, theirs { 0 }; std::vector<std::string> types; };

// Who works at the desktop: a pointer and a keyboard, and what is done with them.
struct Participant {
    std::string             who;                                           // empty: the person
    Upon                    typed_to, over, pressed_on;
    std::set<std::uint16_t> buttons;
    std::set<std::uint32_t> held, swallowed;                               // keys, by their code; those the desktop took for itself
    Screen*                 on { nullptr };                                // the screen its pointer is upon
    std::int32_t            x { 0 }, y { 0 }, held_x { 0 }, held_y { 0 };  // in the pixels of that
    std::optional<Hand>     hand;
    std::uint16_t           ignored { 0 };                                 // pressed upon what the desktop says itself
    bool                    pointing { false };                            // there is a pointer: somebody has moved one
    std::vector<Event>      told_at;                                       // where it is, as the one beneath it was told last
    keys::Keyboard          keyboard;
    std::optional<Copied>   clipboard;
    std::string_view        does;                                          // the step of an act that goes on
    std::uint64_t           acts { 0 }, since { 0 };                       // steps that are done; when the last act was over
};

// Of a place upon an axis, the nearest pixel of so many; and the other way.
// (Less than nothing, or more than the whole: where a held pointer has left the window that tells of it.)
std::int32_t pixel_of(std::int32_t value, std::int32_t of) {
    const auto across = std::int64_t{value} * (of - 1);
    return static_cast<std::int32_t>((across + (across < 0 ? -input::kAxisMost : input::kAxisMost) / 2) / input::kAxisMost);
}
std::int32_t axis_of(std::int32_t pixel, std::int32_t of) {
    const auto last = std::max(of - 1, 1);
    return static_cast<std::int32_t>((std::int64_t{std::clamp(pixel, 0, last)} * input::kAxisMost + last / 2) / last);
}

}  // namespace

struct Desktop::State {
    // ── what is beneath ──
    Options                      options;
    std::unique_ptr<osal::Stage> below;
    bool                         hosted { false }, exchanges { false }, drops { false }, ended { false };
    std::vector<std::unique_ptr<Screen>> screens;                          // the first has the desktop's interface
    std::map<std::string, layout::Point> wanted;                           // where the person put them, by their id
    std::string                  wanted_first;                             // and which has the desktop's interface
    std::map<std::string, int>   shown_on;                                 // which workspace a screen that is gone showed, by its id
    std::map<std::uint32_t, openhal::Device> known;                        // the devices there are, as they were told of
    std::set<std::uint32_t>      typed_screens;                            // where this desktop is itself windows: those that are typed to
    std::map<std::uint32_t, input::Capabilities> devices;
    std::optional<input::Layout> keyboard_layout;
    keys::Layout                 printed;                                  // what the keys are, by the same

    // ── what is upon it ──
    layout::Layout                                  plane;
    std::map<std::uint64_t, std::unique_ptr<Program>> programs;
    std::vector<std::unique_ptr<Program>>           left;                  // ended: their threads joined by whoever turns
    std::uint64_t                                   runs { 0 }, windows { 0 }, version { 1 };

    // ── who works here ──
    Participant                             person;                        // the one who sits at it
    std::map<std::uint32_t, std::unique_ptr<Participant>> mice;            // their other pointers, by the device: they write by one keyboard
    std::uint32_t                           mouse { 0 };                   // the device of the first
    std::map<std::string, std::unique_ptr<Participant>, std::less<>> others;    // agents, by name; one that left is kept, and not seen
    struct Doing {                                                         // an act of one of them
        std::uint64_t           number { 0 };
        Act                     act;
        Participant*            by { nullptr };
        Upon                    window;                                    // what it is done in
        bool                    of_screen { false };                       // its places are
        bool                    first { false }, begun { false };          // none is before it; it goes on
        bool                    placed { false };                          // where it writes is known: it pressed there, or nobody else was in it since
        std::size_t             step { 0 };
        std::deque<Moment>      moments {};                                // of that step, what is left
        std::uint64_t           next { 0 }, until { 0 };
    };
    std::deque<Doing>                       doing;
    std::deque<Acted>                       acted;                         // what came of those that are over, until it is asked for
    std::uint64_t                           acts { 0 };
    std::vector<Facts::LookAt>              look_at;                       // what agents ask a person to look at
    std::vector<Presented>                  presented;                     // where the interface draws windows that are on their way
    struct Waits { Presented at; std::uint64_t version { 0 }; std::chrono::steady_clock::time_point until; };
    std::vector<Waits>                      waiting;                       // … and those it has not heard of yet: where they were
    bool                                    draws_ways { false };          // it says so
    layout::Insets                          kept;                          // of the screen, for it
    bool                                    interface_typed { false };     // a person writes in it

    // ── where programs come in ──
    static constexpr std::uint64_t kComes = 1, kLeaves = 2;
    struct Listens {
        std::string        path;
        Run                run;
        kal_event          waits {};                                      // for somebody who comes, and for being told to leave
        std::jthread       thread;
        ~Listens() {
            if (thread.joinable()) kal_event_post(waits, kLeaves), thread.join();
            if (waits.h) kal_close(kal_handle{kal::kind::event, waits.h});
        }
    };
    std::vector<std::unique_ptr<Listens>> listens;

    // ── the picture ──
    std::uint32_t                           owned { 0 };
    struct PointerSaid { std::uint32_t display { 0 }; std::string name; std::uint64_t drawn { 0 }; bool operator==(const PointerSaid&) const = default; };
    std::optional<PointerSaid>              pointer_said;                  // as what is beneath was told last
    bool                                    has_pointers { false };        // it has them by name
    std::uint64_t                           drawn_pointers { 0 }, pointer_turn { 0 };
    std::map<std::pair<std::string, std::uint32_t>, std::shared_ptr<const PointerDrawn>> pointers_drawn;    // for a name, at a scale
    std::array<Screen::Own, 3>              pointers_told;
    std::map<std::pair<std::string, std::uint32_t>, std::shared_ptr<const PointerDrawn>> dressed;    // by the interface: for a name, at a density
    Desktop::PointerNow                     pointer_is { .version = 1, .moved = 1 };
    bool                                    pointer_moves { false };       // its interface draws the way from one to another
    std::chrono::steady_clock::time_point   pointer_waits;                 // … whose first picture is waited for until then:
    std::uint64_t                           pointer_known { 0 };           // one after this
    cursorkit::Shake                        shake;
    std::map<std::tuple<std::string, std::int32_t, std::uint32_t>, Written> written;
    Written                                                             cross;
    std::uint32_t                                                       cross_in { 0 };

    mutable std::mutex                      mutex;
    std::condition_variable                 rung;
    bool                                    bell { false }, woken { false };

    explicit State(Options given) : options{std::move(given)}, plane{options.layout} {}

    // Held while anything here is read or changed; when it is let go, the programs that have something to hear are rung.
    class Holding {
    public:
        explicit Holding(State& state) : state_{state}, held_{state.mutex} {}
        ~Holding() {
            std::vector<std::function<void()>> bells;
            for (auto& [number, program] : state_.programs)
                if (!program->out.empty() && program->woken) bells.push_back(program->woken);
            held_.unlock();
            for (const auto& ring : bells) ring();
        }
        Holding(const Holding&) = delete;
        Holding& operator=(const Holding&) = delete;
    private:
        State&                       state_;
        std::unique_lock<std::mutex> held_;
    };

    void ring(bool wakes = false) {
        {
            const std::lock_guard held{mutex_of_bell};
            bell = true, woken = woken || wakes;
        }
        rung.notify_all();
    }
    std::mutex mutex_of_bell;

    // ── finding ──────────────────────────────────────────────────────

    Program* program(std::uint64_t number) {
        const auto found = programs.find(number);
        return found == programs.end() ? nullptr : found->second.get();
    }
    static Shape* shape(Program& of, std::uint32_t display) {
        const auto found = std::ranges::find(of.shapes, display, &Shape::display);
        return found == of.shapes.end() ? nullptr : &*found;
    }
    Shape* shape(const Upon& upon) {
        auto* const of = program(upon.program);
        return of ? shape(*of, upon.display) : nullptr;
    }
    std::pair<Program*, Shape*> window(WindowId id) {
        for (auto& [number, of] : programs)
            for (auto& each : of->shapes)
                if (each.window == id && id != 0) return {of.get(), &each};
        return {};
    }
    // The window a surface belongs to.
    static Shape* root(Program& of, std::uint32_t display) {
        auto* each = shape(of, display);
        while (each && each->window == 0 && each->of) each = shape(of, each->of);
        return each;
    }
    static void tell(Program& to, Message message, std::vector<Held> handles = {}) { to.out.emplace_back(std::move(message), std::move(handles)); }
    void each(auto&& does_with) {
        does_with(person);
        for (auto& [device, one] : mice) does_with(*one);
        for (auto& [who, one] : others) does_with(*one);
    }
    static bool persons(const Participant* by) { return !by || by->who.empty(); }
    // Whether the person holds a window, by whichever pointer, or the plane it is upon.
    bool holds_it(WindowId window) const {
        const auto has = [&](const Participant& by) { return by.hand && (by.hand->window == window || by.hand->window == 0); };
        return has(person) || std::ranges::any_of(mice, [&](const auto& each) { return has(*each.second); });
    }

    // ── sizes ────────────────────────────────────────────────────────

    Screen&       first() { return *screens.front(); }
    const Screen& first() const { return *screens.front(); }
    Screen*       screen(std::uint32_t number) const {
        const auto found = std::ranges::find(screens, number, [](const auto& each) { return each->number; });
        return found == screens.end() ? nullptr : found->get();
    }
    Screen* screen_at(layout::Point at) const {
        const auto found = std::ranges::find_if(screens, [&](const auto& each) { return each->place().contains(at); });
        return found == screens.end() ? nullptr : found->get();
    }
    // The one that has the most of a place; none has any of it: nothing.
    Screen* screen_of(const layout::Rect& r) const {
        Screen* most = nullptr;
        double  area = 0;
        for (const auto& each : screens) {
            const auto of = each->place();
            const auto wide = std::min(r.x + r.width, of.x + of.width) - std::max(r.x, of.x), high = std::min(r.y + r.height, of.y + of.height) - std::max(r.y, of.y);
            if (wide > 0 && high > 0 && wide * high > area) area = wide * high, most = each.get();
        }
        return most;
    }
    // Where the person is: the screen of the window they are typed to, or the one their pointer is upon.
    Screen& here() {
        const auto* const s = window(plane.focused().value_or(0)).second;
        return s && s->on && s->seen ? *s->on : person.on ? *person.on : first();
    }
    // What is done to the plane as it is upon a screen: in the workspace view that shows a workspace of its own, which is the
    // current one meanwhile, and places are from its top left. `does` is told how far that is from the first's.
    decltype(auto) upon(Screen& screen, auto&& does) {
        if (&screen == &first() || plane.view() == layout::View::wuxian) return does(layout::Point{0, 0});
        return plane.on(screen.workspace, screen.size(), kept_of(screen), [&]() -> decltype(auto) { return does(screen.at); });
    }
    // The screen whose workspace a window is in, in the workspace view; else the one it was drawn for last.
    Screen& shows_it(const Shape& s) {
        const auto workspace = plane.workspace_of(s.window);
        if (plane.view() == layout::View::workspace && workspace)
            for (const auto& each : screens)
                if (*workspace == (each == screens.front() ? plane.current() : each->workspace)) return *each;
        return *s.on;
    }
    static layout::Rect less(const layout::Rect& r, layout::Point by) { return {r.x - by.x, r.y - by.y, r.width, r.height}; }
    // Which workspace each other one shows is the plane's to know, too.
    void tells_beside() {
        std::vector<int> shown;
        for (const auto& each : screens | std::views::drop(1)) shown.push_back(each->workspace);
        plane.beside(std::move(shown));
    }
    // A workspace comes up on a screen; where another shows it, the two change places.
    void shows(int id, Screen& on) {
        auto& one = first();
        const int before = &on == &one ? plane.current() : on.workspace;
        if (id == before) return;
        const auto other = std::ranges::find_if(screens | std::views::drop(1), [&](const auto& each) { return each.get() != &on && each->workspace == id; });
        const bool of_first = &on != &one && plane.current() == id;
        if (!plane.workspace_info(id) && &on != &one && plane.add_workspace(options.layout.rule, id) == 0) return;
        if (other != (screens | std::views::drop(1)).end()) (*other)->workspace = before;
        if (&on != &one) on.workspace = id;
        tells_beside();
        if (&on == &one) plane.show(id);
        else if (of_first) plane.show(before);
    }
    // One for a screen that has come: what it showed when it was here before, or one that nobody shows.
    int workspace_for(const std::string& id_of) {
        const auto shown = [&](int id) { return id == plane.current() || std::ranges::any_of(screens | std::views::drop(1), [&](const auto& each) { return each->workspace == id; }); };
        if (const auto was = shown_on.find(id_of); was != shown_on.end() && plane.workspace_info(was->second) && !shown(was->second)) return was->second;
        for (const int id : plane.workspaces())
            if (!shown(id)) return id;
        return plane.add_workspace(options.layout.rule);
    }
    // Where the person put them; the others side by side, from the left, in the order they came. The first is at 0, 0.
    void puts_screens() {
        if (const auto it = std::ranges::find(screens, wanted_first, [](const auto& each) { return each->id; }); it != screens.end() && it != screens.begin()) {
            // Another is the first: what each shows stays.
            const int now_shown = plane.current(), then = (*it)->workspace;
            first().workspace = now_shown, (*it)->workspace = 0;
            std::rotate(screens.begin(), it, it + 1);
            tells_beside(), plane.show(then);
        }
        std::vector<layout::Rect> all;
        double                    right = 0;
        const auto                from = wanted.contains(first().id) ? wanted.at(first().id) : layout::Point{};
        for (const auto& each : screens) {
            const auto size = each->size();
            const auto put = wanted.find(each->id);
            const auto at = put == wanted.end() || each == screens.front() ? layout::Point{each == screens.front() ? 0 : right, 0} : layout::Point{put->second.x - from.x, put->second.y - from.y};
            all.push_back({at.x, at.y, size.width, size.height}), right = std::max(right, at.x + size.width);
        }
        const auto at = layout::together(all);
        for (std::size_t n = 0; n < screens.size(); ++n) screens[n]->at = at[n];
    }
    // What windows are kept from: the first screen's is its interface's to say; upon another it is the line of the desktop's strip.
    double         strip_of(const Screen&) const { return kept.top > 0 ? kept.top : 30; }
    layout::Insets kept_of(const Screen& on) const { return &on == &first() ? kept : layout::Insets{.top = strip_of(on)}; }
    // Where every window is, among the screens: in the workspace view each has its own; upon the plane there is one camera, and
    // the plane goes on from one screen to the next.
    std::vector<layout::Placement> placements() {
        auto all = plane.arrange(first().size(), kept);
        if (plane.view() == layout::View::wuxian) {
            if (screens.size() > 1)
                for (auto& each : all) each.visible = each.visible || (!each.collapsed && screen_of(each.rect));
            return all;
        }
        for (const auto& screen : screens | std::views::drop(1))
            for (auto& each : plane.arrange_on(screen->workspace, screen->size(), kept_of(*screen))) {
                each.rect.x += screen->at.x, each.rect.y += screen->at.y;
                all.push_back(each);
            }
        return all;
    }

    // ── a program's side ─────────────────────────────────────────────

    using Handles = std::span<const Held>;

    void take(Program& p, const provider::Memory& m, Handles handles) { 
        // Read, and not looked at in place: a program that makes its file shorter ends nobody else.
        std::vector<Held> own;
        own.push_back(handles.empty() ? Held{} : again(handles[0]));
        p.memories.keep(m, own);
    }
    // The same file once more: a handle is for one who has it, and a connection gives another to the one at its other end.
    static Held again(const Held& handle) {
        auto ends = link::End::pair();
        if (!ends || !ends->first->send(std::as_bytes(std::span("a")), std::span(&handle, 1))) return {};
        auto came = ends->second->receive();
        return came && !came->handles.empty() ? std::move(came->handles[0]) : Held{};
    }
    void take(Program& p, const provider::Forget& f, Handles) { p.memories.forget(f); }

    void take(Program& p, const Open& o, Handles) {
        Shape s{.display = o.display, .of = o.of, .as = o.as, .framed = o.framed, .title = o.title, .logical_width = o.width, .logical_height = o.height, .on = &first()};
        s.by = p.used;
        if (p.run.shell && o.as == As::window && (o.title == "ground" || o.title == "over")) s.layer = o.title == "ground" ? Shape::Layer::ground : Shape::Layer::over, s.framed = false;
        else if (o.as != As::window) {
            const auto* const other = shape(p, o.of);
            if (!other) return tell(p, Gone{o.display, "the one it is of is not there"});
            s.x = static_cast<std::int32_t>(o.x), s.y = static_cast<std::int32_t>(o.y);
        } else {
            s.window = ++windows;
            const auto title = s.framed ? options.layout.title : 0.0;
            const auto before = plane.focused();
            upon(here(), [&](layout::Point) { plane.add(s.window, {o.width / 1.0, o.height + title}, false, {.app_id = p.run.name, .title = o.title}); });
            if (before && !comes_before(p, s)) plane.focus(*before);
        }
        const bool before = comes_before(p, s);
        p.shapes.push_back(std::move(s));
        lay();
        if (o.as != As::list && o.as != As::tip) {
            if (!persons(p.used)) type_to(*p.used, {p.number, o.display});
            if (before) type_to(person, {p.number, o.display});
        }
        look_beneath();
    }

    // Whether the person is typed to in what a program opens. Not in what an agent's act opened, but for a dialog of the very
    // window they are in; nor in a window of an agent's own program while they are at work elsewhere.
    bool comes_before(Program& p, const Shape& s) {
        auto* const in = program(person.typed_to.program);
        if (!in) return true;
        const auto* const of = s.as == As::window ? nullptr : root(p, s.of);
        if (of && in == &p && of == root(p, person.typed_to.display)) return true;
        if (!persons(p.used)) return false;
        return p.used || !p.run.actor.starts_with("agent:") || in == &p || in->persons_until <= now();
    }

    void take(Program& p, const Shut& shut, Handles) { goes(p, shut.display, "it was shut"); }
    void goes(Program& p, std::uint32_t display, std::string_view why) {
        std::vector<std::uint32_t> with;
        for (const auto& s : p.shapes)
            if (s.of == display && s.window == 0) with.push_back(s.display);
        for (const auto each : with) goes(p, each, why);
        const auto* const s = shape(p, display);
        if (!s) return;
        const Upon   it{p.number, display};
        const Upon   before = s->of && s->window == 0 ? Upon{p.number, s->of} : Upon{};
        damage(*s->on, s->around);
        if (s->window) {
            each([&](Participant& by) { if (by.hand && by.hand->window == s->window) by.hand.reset(); });
            plane.remove(s->window);
        }
        each([&](Participant& by) {
            if (by.over == it) leave(by, now());
            if (by.pressed_on == it) by.pressed_on = {};
        });
        std::erase_if(p.shapes, [&](const Shape& each) { return each.display == display; });
        tell(p, Gone{display, std::string(why)});
        for (auto& [who, one] : others)
            if (one->typed_to == it) type_to(*one, before);
        if (person.typed_to == it) person.typed_to = {}, before ? type_to(person, before) : follow_focus();
        lay();
        look_beneath();
    }

    void take(Program& p, const Frame& f, Handles) {
        auto* const s = shape(p, f.display);
        if (!s) return;
        const auto wide = static_cast<std::int32_t>(f.width), high = static_cast<std::int32_t>(f.height);
        const bool other = s->across != wide || s->down != high;
        if (other) s->across = wide, s->down = high, s->pixels.clear(), s->unread.clear();
        auto changed = other || f.changed.empty() ? std::vector<Rect>{{0, 0, wide, high}} : rects_of(f.changed);
        for (auto& r : changed) r = meet(r, {0, 0, wide, high});
        const bool all = std::ranges::any_of(changed, [&](const Rect& each) { return each == Rect{0, 0, wide, high}; });
        if (!all) reads(*s);                                               // what stays of the one before is taken while it lies there
        s->last = {p.memories.at(f.memory), f.offset, f.stride, all};
        // It lies there until the next is shown, and is read when it is drawn. That all of it is there is known now.
        std::array<std::byte, 4> end;
        if (!s->last.memory->read(f.offset + std::uint64_t{f.stride} * (f.height - 1) + (f.width - 1) * 4ull, end)) throw link::Misfit{"a memory is shorter than it was"};
        s->rows = [last = s->last](std::int32_t x, std::int32_t y, std::span<std::uint32_t> into) {
            if (!last.memory->read(last.offset + std::uint64_t{last.stride} * static_cast<std::uint64_t>(y) + static_cast<std::uint64_t>(x) * 4, std::as_writable_bytes(into))) std::ranges::fill(into, 0u);
        };
        s->unread = changed;
        s->waits = f.number;
        if (!s->seen) return;
        if (other || s->at.width != wide || s->at.height != high) return damage(*s->on, s->at);
        for (auto r : changed) r.x += s->at.x, r.y += s->at.y, damage(*s->on, meet(r, s->at));
    }

    void take(Program& p, const Set& set, Handles) {
        auto* const s = shape(p, set.display);
        if (!s) return;
        if (s->title != set.title) s->title = set.title, ++version, damage(*s->on, s->around);
        const auto scale = s->on->scale();
        if (s->window) {
            // Of how it stands it says all with each thing it says, a title: what is other than it was told is what it asks for.
            const auto asks = set.flags ^ s->flags;
            const bool whole = (set.flags & dis::whole_screen) != 0, large = (set.flags & dis::maximised) != 0;
            upon(shows_it(*s), [&](layout::Point) {
                if (asks & dis::whole_screen && whole != plane.fullscreen(s->window)) plane.set_fullscreen(s->window, whole);
                if (asks & dis::maximised && large != plane.maximized(s->window)) plane.toggle_maximized(s->window);
            });
            if (asks & dis::put_away) away(*s, (set.flags & dis::put_away) != 0);
            if (set.flags & dis::before_others && comes_before(p, *s)) type_to(person, {p.number, s->display});
            if (set.width && set.height && resizes(s->window))
                upon(*s->on, [&](layout::Point at) { plane.place(s->window, {s->around.x / scale + s->on->at.x - at.x, s->around.y / scale + s->on->at.y - at.y, set.width / scale, set.height / scale + (s->framed ? options.layout.title : 0)}); });
        } else if (set.width && set.height)
            s->logical_width = static_cast<std::uint32_t>(set.width / scale), s->logical_height = static_cast<std::uint32_t>(set.height / scale);
        lay();
        look_beneath();
    }
    void away(Shape& s, bool put_away) {
        if (((s.flags & dis::put_away) != 0) == put_away) return;
        s.flags ^= dis::put_away;
        damage(*s.on, s.around);
        ++version;
        if (put_away && person.typed_to.display == s.display) person.typed_to = {}, follow_focus(s.window);
    }

    void take(Program& p, const Pointer& pointer, Handles) {
        auto* const s = shape(p, pointer.display);
        if (!s) return;
        s->cursor = pointer.name, s->cursor_drawn = pointer.memory ? drawn_by(p, pointer) : nullptr;
    }
    // It is taken now: its program may draw the next one in the same place.
    std::shared_ptr<const PointerDrawn> drawn_by(Program& p, const Pointer& pointer) {
        const auto [wide, high] = std::pair{pointer.width, pointer.height};
        if (wide == 0 || high == 0 || wide > kMostPointer || high > kMostPointer || pointer.hot_x >= wide || pointer.hot_y >= high) throw link::Misfit{"a pointer of no such size"};
        PointerDrawn drawn{++drawn_pointers, wide, high, pointer.hot_x, pointer.hot_y, std::vector<std::uint32_t>(std::size_t{wide} * high)};
        if (!p.memories.at(pointer.memory)->read(pointer.offset, std::as_writable_bytes(std::span(drawn.pixels)))) throw link::Misfit{"a memory is shorter than its pointer"};
        return std::make_shared<const PointerDrawn>(std::move(drawn));
    }
    void take(Program& p, const Hold& hold, Handles) {
        if (auto* const s = shape(p, hold.display)) s->holds = hold.pointer;
    }
    void take(Program& p, const Areas& areas, Handles) {
        if (auto* const s = shape(p, areas.display)) s->areas = areas.areas;
    }
    void take(Program& p, const Typing& typing, Handles) {
        if (auto* const s = shape(p, typing.display)) s->typing = typing, tells_typing();
    }

    // ── the clipboard: of each who works here their own; the person's is that of the system beneath too ──

    struct Pasted { std::uint64_t of { 0 }, to { 0 }; std::string type; };    // to 0: what is beneath asked
    std::vector<Pasted>   pastes;
    std::uint64_t         copies { 1ull << 40 }, brings { 0 };             // its own numbers, beyond those beneath. brings: the number of what a person holds, of what is beneath
    Upon                  brought;                                         // over whom

    static Offer offer_of(const Copied& copied) { return {.place = openhal::display::Place::clipboard, .number = copied.number, .types = copied.types}; }
    // What a program offers is of who used it last. Those told of it are the programs that one uses.
    void copied(std::uint64_t by, const Offer& offer) {
        const auto* const p = program(by);
        puts(p && !persons(p->used) ? *p->used : person, by, offer);
    }
    void puts(Participant& whose, std::uint64_t by, const Offer& offer) {
        if (whose.clipboard) {
            const auto of = whose.clipboard->number;
            std::vector<Pasted> late;
            std::erase_if(pastes, [&](const Pasted& asked) { return asked.of == of && (late.push_back(asked), true); });
            for (const auto& asked : late) gives(asked, {.number = asked.of, .type = asked.type}, {});
        }
        whose.clipboard = Copied{++copies, by, offer.number, offer.types};
        for (auto& [number, p] : programs) {
            if (persons(&whose) ? !persons(p->used) : p->used != &whose) continue;
            p->offered = whose.clipboard->number;
            if (number != by) tell(*p, offer_of(*whose.clipboard));
        }
        if (by != 0 && exchanges && persons(&whose)) below->say(offer_of(*whose.clipboard));
    }
    void asks(std::uint64_t by, const Ask& ask) {
        const Pasted  asked{ask.number, by, ask.type};
        const Copied* there = nullptr;
        // Of the one it was told of, and of no other.
        if (const auto* const p = program(by); p ? p->offered == ask.number : by == 0)
            each([&](const Participant& one) { if (one.clipboard && one.clipboard->number == ask.number && (by != 0 || &one == &person)) there = &*one.clipboard; });
        if (!there || !std::ranges::contains(there->types, ask.type)) return gives(asked, {.number = ask.number, .type = ask.type}, {});
        pastes.push_back(asked);
        const Ask to{there->theirs, ask.type};
        if (there->program == 0) below->say(to);
        else if (auto* const p = program(there->program)) tell(*p, to);
    }
    // What was asked for has come from who has it.
    void given(std::uint64_t by, const Give& give, Handles handles) {
        each([&](const Participant& one) {
            if (!one.clipboard || one.clipboard->program != by || one.clipboard->theirs != give.number) return;
            const auto is_it = [&, of = one.clipboard->number](const Pasted& asked) { return asked.of == of && asked.type == give.type; };
            for (const auto& asked : pastes)
                if (is_it(asked)) gives(asked, give, handles);
            std::erase_if(pastes, is_it);
        });
    }
    void gives(const Pasted& asked, Give give, Handles handles) {
        give.number = asked.of;
        if (asked.to == 0) return void(below->say(give, handles));
        std::vector<Held> own;
        for (const auto& each : handles) own.push_back(again(each));
        if (auto* const p = program(asked.to)) tell(*p, std::move(give), std::move(own));
    }
    void take(Program& p, const Offer& offer, Handles) { copied(p.number, offer); }
    void take(Program& p, const Ask& ask, Handles) {
        if (brings == ask.number && brought.program == p.number) below->say(ask);
        else asks(p.number, ask);
    }
    void take(Program& p, const Give& give, Handles handles) { given(p.number, give, handles); }
    void on(const Offer& offer, Handles) {
        if (offer.place == openhal::display::Place::clipboard) return puts(person, 0, offer);
        // Files a person brings from beneath: offered to what they are held over.
        auto* const on = screen(offer.display);
        const auto [p, s] = on ? beneath(*on, static_cast<std::int32_t>(offer.x), static_cast<std::int32_t>(offer.y)) : std::pair<Program*, Shape*>{};
        const Upon to = s ? Upon{p->number, s->display} : Upon{};
        if (auto* const before = program(brought.program); before && !(brought == to)) tell(*before, Offer{.place = offer.place, .number = offer.number, .display = brought.display});
        brought = to, brings = offer.number;
        if (!s) return;
        auto here = offer;
        const auto [x, y] = s->on->of(*on, static_cast<std::int32_t>(offer.x), static_cast<std::int32_t>(offer.y));
        here.display = s->display, here.x = static_cast<std::uint32_t>(x - s->at.x), here.y = static_cast<std::uint32_t>(y - s->at.y);
        tell(*p, std::move(here));
    }
    void on(const Files& files, Handles handles) {
        std::vector<Held> own;
        for (const auto& each : handles) own.push_back(again(each));
        if (auto* const p = program(brought.program)) tell(*p, files, std::move(own));
    }
    void on(const Ask& ask, Handles) { asks(0, ask); }
    void on(const Give& give, Handles handles) { given(0, give, handles); }
    // What a program had copied is gone with it.
    void forgets(std::uint64_t of) {
        std::erase_if(pastes, [&](const Pasted& asked) { return asked.to == of; });
        each([&](Participant& whose) { if (whose.clipboard && whose.clipboard->program == of) puts(whose, of, {}); });
    }

    // ── where everything lies ────────────────────────────────────────

    // The plane arranged anew, and every program told what is other.
    void lay() {
        if (screens.empty()) return;
        const auto placed = placements();
        for (auto& [number, p] : programs) {
            for (auto& s : p->shapes) {
                if (s.window == 0) continue;
                const auto it = std::ranges::find(placed, s.window, &layout::Placement::id);
                if (it != placed.end() && it->visible) waits(s, it->rect);
                if (it != placed.end()) s.place = it->rect;
                if (const bool shown = it != placed.end() && it->visible && !(s.flags & dis::put_away); std::exchange(s.shown, shown) != shown) ++version;
                // Where it is drawn now: where its interface says, while it is on its way.
                const Presented* const now = drawn_at(s.window);
                const bool moves = now != nullptr;
                if (std::exchange(s.opacity, moves ? now->opacity : 1.0) != s.opacity) damage(*s.on, s.around);
                const bool there = moves ? now->opacity > 0 : s.shown;
                if (it != placed.end()) {
                    // One that its workspace arranges goes on beyond the edge of its screen, and not upon the next.
                    s.within = plane.view() == layout::View::workspace && (it->tiled || it->maximized || it->fullscreen);
                    if (auto* const on = s.within ? &shows_it(s) : screen_of(it->rect)) comes_upon(s, *on);
                }
                const auto& screen = *s.on;
                const auto  around = moves ? screen.upon(now->at) : it == placed.end() ? s.around : screen.upon(it->rect);
                auto        at = around;
                if (it != placed.end()) {
                    const bool   titled = s.framed && !it->fullscreen;
                    const double title = titled ? options.layout.title * it->zoom * (moves && it->rect.width > 0 ? now->at.width / it->rect.width : 1.0) : 0;
                    const auto   high = std::min(screen.pixels(title), at.height);
                    at.y += high, at.height -= high;
                    if (it->collapsed) at.height = 0;
                    else {
                        const auto wide = std::max(1.0, std::round(it->rect.width / it->zoom * screen.scale()));
                        const auto tall = std::max(1.0, std::round((it->rect.height / it->zoom - (titled ? options.layout.title : 0)) * screen.scale()));
                        s.logical_width = static_cast<std::uint32_t>(std::lround(wide / screen.scale())), s.logical_height = static_cast<std::uint32_t>(std::lround(tall / screen.scale()));
                        says(*p, s, static_cast<std::uint32_t>(wide), static_cast<std::uint32_t>(tall));
                    }
                }
                laid(*p, s, around, at, there);
                stands(*p, s, it == placed.end() ? nullptr : &*it);
            }
            // What lies upon a window, in the order it came.
            for (auto& s : p->shapes) {
                if (s.window != 0) continue;
                if (s.layer != Shape::Layer::windows) {
                    const auto whole = first().whole();
                    comes_upon(s, first());
                    says(*p, s, static_cast<std::uint32_t>(whole.width), static_cast<std::uint32_t>(whole.height));
                    laid(*p, s, whole, whole, true);
                    stands(*p, s, nullptr);
                    continue;
                }
                const auto* const other = shape(*p, s.of);
                if (!other) continue;
                comes_upon(s, *other->on);
                const auto& screen = *s.on;
                const auto wide = std::max(1, std::min(screen.pixels(s.logical_width), screen.width)), tall = std::max(1, std::min(screen.pixels(s.logical_height), screen.height));
                Rect at{0, 0, wide, tall};
                if (beside(s.as)) at.x = other->at.x + s.x, at.y = other->at.y + s.y;
                else at.x = other->at.x + (other->at.width - wide) / 2, at.y = other->at.y + (other->at.height - tall) / 2;
                at.x = std::max(0, std::min(at.x, screen.width - wide)), at.y = std::max(0, std::min(at.y, screen.height - tall));
                says(*p, s, static_cast<std::uint32_t>(wide), static_cast<std::uint32_t>(tall));
                laid(*p, s, s.framed ? Rect{at.x - 1, at.y - 1, at.width + 2, at.height + 2} : at, at, other->seen);
                stands(*p, s, nullptr);
            }
        }
    }
    // It is drawn for another screen from now on: at that one's density and pace.
    void comes_upon(Shape& s, Screen& on) {
        if (s.on == &on) return;
        damage(*s.on, s.around);
        if (s.on->density != on.density || s.on->refresh != on.refresh) s.wide = 0;
        s.around = on.of(*s.on, s.around), s.at = on.of(*s.on, s.at), s.on = &on;
        damage(on, s.around);
    }
    const Presented* drawn_at(WindowId window) const {
        if (const auto it = std::ranges::find(waiting, window, [](const Waits& w) { return w.at.window; }); it != waiting.end()) return &it->at;
        const auto it = std::ranges::find(presented, window, &Presented::window);
        return it == presented.end() ? nullptr : &*it;
    }
    // A window put elsewhere waits where it is drawn, for who draws its way there; one that is new, unseen.
    void waits(const Shape& s, const layout::Rect& to) {
        if (!draws_ways || s.place == to || holds_it(s.window)) return;
        const bool first = s.place.width <= 0;
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds{62'500};
        if (const auto it = std::ranges::find(waiting, s.window, [](const Waits& w) { return w.at.window; }); it != waiting.end()) return void(it->version = version + 1);
        const Presented* const was = drawn_at(s.window);
        waiting.push_back({.at = was ? *was : Presented{s.window, first ? to : s.place, first ? 0.0 : 1.0}, .version = version + 1, .until = until});
    }
    // Those nobody has drawn a way for in time are where they are.
    void waited() {
        const auto now = std::chrono::steady_clock::now();
        if (std::erase_if(waiting, [&](const Waits& w) { return w.until <= now; })) lay();
    }
    void laid(const Program& p, Shape& s, const Rect& around, const Rect& at, bool seen) {
        if (s.around == around && s.at == at && s.seen == seen) return;
        damage(*s.on, s.around), damage(*s.on, around);
        // An agent's pointer is at a place in what it works in, and goes along with that.
        for (auto& [who, by] : others) {
            if (by->over != Upon{p.number, s.display} || (at.x == s.at.x && at.y == s.at.y)) continue;
            if (draws(*by)) damage(*by->on, mark_at(*by));
            const auto [x, y] = place_of(*by, s);
            by->on = s.on, by->x = x + at.x - s.at.x, by->y = y + at.y - s.at.y;
            if (draws(*by)) damage(*by->on, mark_at(*by));
        }
        s.around = around, s.at = at, s.seen = seen;
        ++version;
    }
    void says(Program& p, Shape& s, std::uint32_t wide, std::uint32_t high) {
        if (s.wide == wide && s.high == high) return;
        s.wide = wide, s.high = high;
        const Mode mode{wide, high, s.on->refresh};
        tell(p, Display{.display = s.display, .origin = Origin::hosted, .density = s.on->density, .mode = mode.packed(), .modes = {mode.packed()}});
    }
    // How it stands, told where that is other.
    void stands(Program& p, Shape& s, const layout::Placement* placed) {
        auto flags = s.flags & dis::put_away;
        if (s.seen) flags |= dis::seen;
        if (placed && (placed->maximized || placed->tiled)) flags |= dis::maximised;
        if (placed && placed->fullscreen) flags |= dis::whole_screen;
        if (typed_in(p, s)) flags |= dis::typed_to;
        if (std::exchange(s.flags, flags) != flags) tells_state(p, s);
    }
    static bool typed_in(const Program& p, const Shape& s) { return p.typist && p.typist->typed_to == Upon{p.number, s.display}; }
    // Whose keys it hears, or where in it, is other: that alone is told.
    void tells_typed(Program& p) {
        for (auto& s : p.shapes) {
            const auto flags = (s.flags & ~std::uint32_t{dis::typed_to}) | (typed_in(p, s) ? std::uint32_t{dis::typed_to} : 0);
            if (std::exchange(s.flags, flags) != flags) tells_state(p, s);
        }
    }
    void tells_state(Program& p, Shape& s) {
        const auto place = [](std::int32_t v) { return static_cast<std::uint32_t>(v); };
        tell(p, openhal::display::State{s.display, s.flags, place(-s.at.x), place(-s.at.y), place(s.on->width), place(s.on->height)});
        damage(*s.on, s.around);
        ++version;
    }

    // ── what comes from beneath ──────────────────────────────────────

    void listen() {
        std::vector<Held> handles;
        while (auto message = below->hear(handles)) {
            std::visit([&]<class M>(const M& each) {
                if constexpr (requires { on(each); }) on(each);
                else if constexpr (requires { on(each, Handles{handles}); }) on(each, Handles{handles});
            }, *message);
            handles.clear();
        }
    }
    void on(const provider::There& there) { known[there.number] = there.device; }
    void on(const Display& d) {
        auto*      it = screen(d.display);
        const bool comes = it == nullptr;
        if (comes) {
            auto        made = std::make_unique<Screen>();
            const auto& device = known[d.display];
            made->number = d.display;
            made->id = device.id.empty() ? std::format("screen-{}", d.display) : device.id;
            made->name = device.name.empty() ? made->id : device.name;
            // Two of a kind have one name: they are told apart.
            if (const auto same = std::ranges::count_if(screens, [&](const auto& each) { return each->name == made->name || each->name.starts_with(made->name + " · "); })) made->name = std::format("{} · {}", made->name, same + 1);
            it = made.get();
            if (!screens.empty()) made->workspace = workspace_for(made->id);
            screens.push_back(std::move(made));
        }
        const auto mode = Mode::of(d.mode);
        it->density = d.density, it->refresh = mode.refresh;
        it->width = static_cast<std::int32_t>(mode.width), it->height = static_cast<std::int32_t>(mode.height);
        if (comes && !hosted) below->say(Take{d.display, 0});
        if (screens.size() == 1 && comes)
            each([&](Participant& by) { by.on = it, by.x = it->width / 2, by.y = it->height / 2; });
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes)
                if (s.on == it) s.wide = 0;                             // the density may be another: they are told again
        screens_are_other();
    }
    void screens_are_other() {
        puts_screens(), tells_beside(), tells_again();
        arranged();
        pointer_said.reset();                                              // one that came knows of none
    }
    void on(const Gone& g) {
        devices.erase(g.number), known.erase(g.number), typed_screens.erase(g.number);
        if (mouse == g.number) mouse = 0;
        if (const auto at = mice.find(g.number); at != mice.end()) {
            auto& by = *at->second;
            for (const auto button : by.buttons)
                if (auto* const p = program(by.over.program)) report(*p, {{ev::key, button, 0}}, now());
            leave(by, now()), damage(*by.on, mark_at(by));
            mice.erase(at);
            return arranged();
        }
        const auto it = std::ranges::find(screens, g.number, [](const auto& each) { return each->number; });
        if (it == screens.end()) return;
        if (screens.size() == 1) return void(ended = true);
        // What it showed is a workspace as before, and comes up there again when it is back.
        const auto gone = std::move(*it);
        const bool was_first = it == screens.begin();
        screens.erase(it);
        auto& one = first();
        if (was_first) shown_on[gone->id] = plane.current(), plane.show(std::exchange(one.workspace, 0));
        else shown_on[gone->id] = gone->workspace;
        each([&](Participant& by) {
            if (by.on == gone.get()) by.on = &one, by.x = std::clamp(by.x, 0, one.width - 1), by.y = std::clamp(by.y, 0, one.height - 1);
            if (by.hand && by.hand->on == gone.get()) by.hand.reset();
        });
        if (pointed_on == gone.get()) pointed_on = &one;
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes)
                if (s.on == gone.get()) s.on = &one, s.wide = 0, s.around = {}, s.at = {};
        if (gone->flight)
            for (const auto& [number, display, frame] : gone->flight->of)
                if (auto* const p = program(number)) tell(*p, Shown{display, frame, now()});
        screens_are_other();
    }
    void on(const Asked& asked) {
        if (auto* const s = screen(asked.display); s && s != &first()) return void(below->say(Shut{asked.display}));    // a window that is another screen of it
        ended = true;
    }
    void on(const Shown& shown) {
        auto* const s = screen(shown.display);
        if (!s || !s->flight || s->flight->number != shown.number) return;
        for (const auto& [number, display, frame] : std::exchange(s->flight, std::nullopt)->of)
            if (auto* const p = program(number)) {
                if (auto* const of = shape(*p, display)) ++of->frames;
                tell(*p, Shown{display, frame, shown.when});
            }
    }
    void on(const input::Layout& layout) {
        each([&](Participant& by) { by.keyboard.hear(layout); });
        printed.hear(layout), keyboard_layout = layout;
        for (auto& [number, p] : programs) tell(*p, layout);
    }
    void on(const input::Capabilities& c) { devices[c.device] = c; }
    void on(const input::Report& report) {
        const auto device = devices.find(report.device);
        if (device == devices.end()) return;
        std::vector<Event> events;
        for (const auto each : report.events) events.push_back(Event::of(each));
        const auto kinds = device->second.kinds;
        if (kinds & input::kind::keyboard)
            for (const auto& e : events)
                if (e.type == ev::key && !(e.code >= 0x100 && e.code < 0x160)) typed(e.code, e.value, report.when);
        if (kinds & (input::kind::pointer | input::kind::pen)) pointed(pointer_of(report.device), device->second.display, events, report.when);
        if (kinds & input::kind::touch) touched(device->second, events, report.when);
    }
    // Each mouse is a pointer. (Where the desktop is itself a window, the system beneath has made one of them all.)
    Participant& pointer_of(std::uint32_t device) {
        if (hosted || mouse == 0 || mouse == device) return mouse = device, person;
        auto& one = mice[device];
        if (!one) {
            one = std::make_unique<Participant>();
            one->on = person.on, one->x = person.x, one->y = person.y;
        }
        return *one;
    }
    // Where the desktop is itself a window: it is typed to, or it is not, and then nothing upon it is.
    void on(const openhal::display::State& s) {
        if (!hosted || !screen(s.display)) return;
        s.flags & dis::typed_to ? void(typed_screens.insert(s.display)) : void(typed_screens.erase(s.display));
        if (const bool now_ = !typed_screens.empty(); std::exchange(awake, now_) != now_) now_ ? follow_focus() : type_to(person, {});
    }
    // Text as an input method beneath made it: for who is typed to.
    void on(const Text& text) {
        auto* const s = shape(person.typed_to);
        if (!s || !s->typing.wanted) return;
        auto to = text;
        to.display = s->display;
        auto& p = *program(person.typed_to.program);
        uses(p, person, kWrites);
        tell(p, to);
    }
    bool methods { false }, awake { true };                                // what is beneath makes text of keys; and has the desktop typed to
    // Where the text goes that is typed, for the input method beneath to show its own there.
    void tells_typing() {
        if (!methods || screens.empty()) return;
        const auto* const s = shape(person.typed_to);
        Typing typing{.display = s ? s->on->number : first().number};
        if (s && s->typing.wanted) {
            typing = s->typing, typing.display = s->on->number;
            typing.x += static_cast<std::uint32_t>(s->at.x), typing.y += static_cast<std::uint32_t>(s->at.y);
        }
        below->say(typing);
    }

    // ── keys ─────────────────────────────────────────────────────────

    static constexpr std::array<std::uint16_t, 8> kModifiers{29, 97, 42, 54, 56, 100, 125, 126};    // Ctrl, Shift, Alt and Super, on either side
    // The desktop's own combinations; true where it was one.
    bool own(std::uint32_t symbol, std::uint32_t mods, std::uint16_t code) {
        const bool super = (mods & opensal::mod::super) != 0, alt = (mods & opensal::mod::alt) != 0;
        if (alt && symbol == keys::sym::tab) return next(), true;
        if (!super) return false;
        constexpr std::uint16_t kDigit1 = 2, kDigit9 = 10, kW = 17, kQ = 16, kF = 33, kUp = 103, kLeft = 105, kRight = 106, kDown = 108, kSpace = 57;
        if (code >= kDigit1 && code <= kDigit9) return shows(code - kDigit1 + 1, here()), arranged(), true;
        switch (code) {
            case kW: plane.set_view(plane.view() == layout::View::workspace ? layout::View::wuxian : layout::View::workspace); break;
            case kF: if (const auto id = plane.focused()) upon(here(), [&](layout::Point) { plane.toggle_fullscreen(*id); }); break;
            case kQ: if (const auto [p, s] = window(plane.focused().value_or(0)); s) tell(*p, Asked{s->display}); return true;
            case kLeft: goes_beside(layout::Direction::left); break;
            case kRight: goes_beside(layout::Direction::right); break;
            case kUp: goes_beside(layout::Direction::up); break;
            case kDown: goes_beside(layout::Direction::down); break;
            // The interface's own: it is typed to, and is told the chord whole, what is held with the stroke too.
            case kSpace:
                interface_typed = true, type_to(person, interface());
                if (auto* const p = program(person.typed_to.program))
                    for (const auto key : person.held)
                        if (std::ranges::contains(kModifiers, key)) tell(*p, input::Report{kKeyboard, now(), {Event{ev::key, static_cast<std::uint16_t>(key), 1}.packed()}});
                return false;
            default: return false;
        }
        return arranged(), true;
    }
    // The window beside the one that is typed to; past the last, one on the next screen.
    void goes_beside(layout::Direction way) {
        const auto before = plane.focused();
        auto&      on = here();
        upon(on, [&](layout::Point) { plane.move_focus(way); });
        if (plane.focused() != before || screens.size() < 2 || plane.view() == layout::View::wuxian) return;
        const auto r = on.place();
        const auto x = way == layout::Direction::left ? r.x - 1 : way == layout::Direction::right ? r.x + r.width + 1 : r.x + r.width / 2;
        const auto y = way == layout::Direction::up ? r.y - 1 : way == layout::Direction::down ? r.y + r.height + 1 : r.y + r.height / 2;
        auto* const next = screen_at({x, y});
        if (!next) return;
        const Shape* nearest = nullptr;
        for (const auto& [number, p] : programs)
            for (const auto& s : p->shapes)
                if (s.window && s.seen && s.on == next && (!nearest || std::abs(s.around.x + next->at.x * next->scale() - x * next->scale()) < std::abs(nearest->around.x + next->at.x * next->scale() - x * next->scale()))) nearest = &s;
        if (nearest) plane.focus(nearest->window);
    }
    // The upper layer of its interface; of none, who is typed to now.
    Upon interface() {
        for (const auto& [number, p] : programs)
            for (const auto& s : p->shapes)
                if (s.layer == Shape::Layer::over && !p->over) return {number, s.display};
        return person.typed_to;
    }
    // The next of the windows, in the order they came.
    void next() {
        std::vector<WindowId> all;
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes)
                if (s.window) all.push_back(s.window);
        if (all.size() < 2) return;
        std::ranges::sort(all);
        const auto after = std::ranges::upper_bound(all, plane.focused().value_or(0));
        reveal(after == all.end() ? all.front() : *after);
    }
    void reveal(WindowId id) {
        if (const auto [p, s] = window(id); s) away(*s, false);
        if (const auto workspace = plane.workspace_of(id); workspace && plane.view() == layout::View::workspace && *workspace != plane.current() && std::ranges::none_of(screens | std::views::drop(1), [&](const auto& each) { return each->workspace == *workspace; })) shows(*workspace, here());
        plane.focus(id);
        arranged();
    }
    void arranged() { follow_focus(), lay(), damage_all(), ++version, look_beneath(); }

    void typed(std::uint16_t code, std::int32_t value, std::uint64_t when) {
        const auto [symbol, mods] = person.keyboard.strikes(code, value);
        if (value == 1 && own(symbol, mods, code)) return void(person.swallowed.insert(code));
        if (value == 0 && person.swallowed.erase(code)) return;            // of a key the programs did not see go down
        value ? void(person.held.insert(code)) : void(person.held.erase(code));
        auto* const s = shape(person.typed_to);
        if (!s) return;
        auto& p = *program(person.typed_to.program);
        uses(p, person, kWrites);
        keyed(p, *s, code, value, methods ? 0 : keys::written(symbol, mods), when);
    }
    // A key as a program hears it, and what it writes, where no input method does that.
    static void keyed(Program& p, const Shape& s, std::uint16_t code, std::int32_t value, char32_t writes, std::uint64_t when) {
        tell(p, input::Report{kKeyboard, when, {Event{ev::key, code, value}.packed()}});
        if (s.typing.wanted && value && writes >= U' ' && writes != 0x7f) tell(p, Text{s.display, true, keys::utf8(writes), 0, 0});
    }
    void type_to(Participant& by, Upon to) {
        if (persons(&by) && &by != &person) return type_to(person, to);
        const bool own = &by == &person;
        if (own && !awake) to = {};
        auto* const p = program(to.program);
        if (to == by.typed_to && (!p || p->typist == &by || p->at_work)) return;
        // What they hold is let go for who was typed to.
        auto* const was = program(by.typed_to.program);
        if (was && was->typist == &by) {
            lets_keys_go(*was, by);
            if (was != p) was->typist = !own && person.typed_to.program == was->number ? &person : nullptr;
        }
        by.typed_to = to;
        if (p && (!own || !p->at_work)) {
            if (p->typist && p->typist != &by) lets_keys_go(*p, *p->typist);
            p->typist = &by;
        }
        ++version;
        if (!own) {
            for (auto* const each : {was, p == was ? nullptr : p})
                if (each) tells_typed(*each);
            return;
        }
        if (p)
            if (const auto* const of = root(*p, to.display); of && of->window && plane.focused() != of->window) plane.focus(of->window);
        tells_typing();
        lay();
        damage_all();
    }
    static void lets_keys_go(Program& p, const Participant& of) {
        for (const auto code : of.held) tell(p, input::Report{kKeyboard, now(), {Event{ev::key, static_cast<std::uint16_t>(code), 0}.packed()}});
    }
    // Somebody uses a program: it pastes what they copied. Where the person comes, an agent goes.
    void uses(Program& p, Participant& by, std::uint64_t keeps = 0) {
        if (persons(&by) && &by != &person) return uses(p, person, keeps);
        if (&by == &person) {
            p.persons_until = std::max(p.persons_until, now() + keeps);
            if (p.at_work) cuts(p);
        }
        p.used = &by;
        if (!by.clipboard) {
            if (p.offered == 0) return;
            by.clipboard = Copied{.number = ++copies};
        }
        if (std::exchange(p.offered, by.clipboard->number) != by.clipboard->number) tell(p, offer_of(*by.clipboard));
    }
    // Who is typed to is the window the plane has focused, or what lies upon it.
    void follow_focus(WindowId but = 0) {
        if (interface_typed) return type_to(person, interface());
        auto id = plane.focused().value_or(0);
        if (id == but && but != 0) {
            id = 0;
            for (auto& [number, p] : programs)
                for (auto& s : p->shapes)
                    if (s.window && s.window != but && s.seen) id = s.window;
            if (id) plane.focus(id);
        }
        const auto [p, s] = window(id);
        type_to(person, s ? top_of(*p, *s) : Upon{});
    }
    // Of a window, itself or the dialog that lies upon it.
    static Upon top_of(const Program& p, const Shape& s) {
        auto on = s.display;
        for (bool found = true; found;) {
            found = false;
            for (const auto& each : p.shapes)
                if (each.of == on && each.window == 0 && !beside(each.as)) on = each.display, found = true;
        }
        return {p.number, on};
    }

    // ── the pointer ──────────────────────────────────────────────────

    // The windows, the topmost first, each with what lies upon it.
    std::vector<std::pair<Program*, Shape*>> before() {
        std::vector<std::pair<Program*, Shape*>> all;
        const auto placed = placements();
        const auto own = [&](Shape::Layer layer) {
            for (auto& [number, p] : programs)
                for (auto& s : p->shapes | std::views::reverse)
                    if (const auto* const of = root(*p, s.display); of && of->window == 0 && of->layer == layer && layer != Shape::Layer::windows) all.emplace_back(p.get(), &s);
        };
        own(Shape::Layer::over);
        for (const auto& each : placed | std::views::reverse) {
            const auto [p, s] = window(each.id);
            if (!s || !s->seen) continue;
            for (auto& other : p->shapes | std::views::reverse)
                if (other.window == 0 && root(*p, other.display) == s) all.emplace_back(p, &other);
            all.emplace_back(p, s);
        }
        own(Shape::Layer::ground);
        return all;
    }
    // ── what the desktop says itself ─────────────────────────────────

    Trusted                               own_words;
    std::chrono::steady_clock::time_point asked_at;
    bool                                  by_person { false };             // a person's own device moved the pointer last
    std::vector<Said>                     answers;
    std::uint64_t                         logged { 0 }, remarks { 0 };
    Screen*                               pointed_on { nullptr };          // where a person's own device put the pointer last
    std::int32_t                          person_x { 0 }, person_y { 0 };
    static Rect rect_of(const trusted::Panel& panel) { return {panel.at.x, panel.at.y, panel.at.width, panel.at.height}; }
    bool                                  dark_ { false };
    Looks looks() const { return {.dark = dark_ ? openhal::display::Known::yes : openhal::display::Known::no}; }
    void tells_again() {
        for (const auto& screen : screens) {
            const trusted::Look look{.dark = dark_, .phrases = options.phrases, .writes = write_, .scale = screen->scale(), .strip = strip_of(*screen)};
            const auto was = rect_of(screen->strip);
            for (auto* const panel : {&screen->strip, &screen->card}) damage(*screen, rect_of(*panel));
            screen->strip = trusted::strip(own_words, look), screen->card = trusted::card(own_words, look);
            for (auto* const panel : {&screen->strip, &screen->card}) damage(*screen, rect_of(*panel));
            if (rect_of(screen->strip) != was) ++version;
        }
    }
    // Its strip is away while a window fills that screen; a question is not.
    std::vector<const trusted::Panel*> panels(const Screen& on) const {
        std::vector<const trusted::Panel*> out;
        const bool filled = plane.view() == layout::View::workspace && std::ranges::any_of(programs, [&](const auto& each) {
            return std::ranges::any_of(each.second->shapes, [&](const Shape& s) { return s.window && s.on == &on && s.seen && plane.fullscreen(s.window); });
        });
        if (!on.strip.pixels.empty() && !(on.card.pixels.empty() && filled)) out.push_back(&on.strip);
        if (!on.card.pixels.empty()) out.push_back(&on.card);
        return out;
    }
    bool trusted_at(const Screen& on, std::int32_t at_x, std::int32_t at_y) const {
        return std::ranges::any_of(panels(on), [&](const auto* panel) { return panel->at.has(at_x, at_y); });
    }
    void answered(const Participant& by) {
        for (const auto* const panel : panels(*by.on))
            for (const auto& button : panel->buttons) {
                if (!button.at.has(by.x - panel->at.x, by.y - panel->at.y)) continue;
                if (panel == &by.on->card && std::chrono::steady_clock::now() - asked_at < std::chrono::milliseconds{500}) continue;
                answers.push_back(button.means);
                ring(true);
            }
    }

    static bool has(const Rect& r, std::int32_t at_x, std::int32_t at_y) { return at_x >= r.x && at_y >= r.y && at_x < r.x + r.width && at_y < r.y + r.height; }
    // Whether there may be something of it upon a screen.
    static bool upon_it(const Shape& s, const Screen& on) { return s.on == &on || !s.within; }
    // The topmost that takes a pointer there. One that a modal dialog keeps a person from takes none.
    std::pair<Program*, Shape*> beneath(const Screen& on, std::int32_t from_x, std::int32_t from_y) {
        if (trusted_at(on, from_x, from_y)) return {};
        for (const auto& [p, s] : before()) {
            const auto [at_x, at_y] = s->on->of(on, from_x, from_y);
            if (s->as == As::tip || !upon_it(*s, on) || !has(s->around, at_x, at_y)) continue;
            // Where the interface's upper layer is clear, there is nothing of it. (Of one that was not drawn yet nothing is read.)
            if (s->layer == Shape::Layer::over) {
                if (s->across != s->on->width || s->down != s->on->height) continue;
                if (s->pixels.empty()) reads(*s);
                if (s->pixels[static_cast<std::size_t>(at_y) * static_cast<std::size_t>(s->across) + static_cast<std::size_t>(at_x)] >> 24 < 16) continue;
            }
            const bool kept = std::ranges::any_of(p->shapes, [&](const Shape& other) { return other.as == As::modal && other.of == s->display; });
            if (kept) return {};
            return {p, s};
        }
        return {};
    }
    std::pair<Program*, Shape*> beneath(layout::Point at) {
        const auto* const on = screen_at(at);
        return on ? beneath(*on, on->pixels(at.x - on->at.x), on->pixels(at.y - on->at.y)) : std::pair<Program*, Shape*>{};
    }
    std::pair<Program*, Shape*> beneath(const Participant& by) { return beneath(*by.on, by.x, by.y); }
    // Where a pointer is, in the pixels a surface is laid in.
    static std::pair<std::int32_t, std::int32_t> place_of(const Participant& by, const Shape& s) { return s.on->of(*by.on, by.x, by.y); }
    static bool within(const Participant& by, const Shape& s) {
        const auto [x, y] = place_of(by, s);
        return has(s.at, x, y);
    }
    void report(Program& p, std::vector<Event> events, std::uint64_t when) {
        input::Report r{.device = kPointer, .when = when};
        for (const auto& e : events) r.events.push_back(e.packed());
        tell(p, std::move(r));
    }
    void leave(Participant& by, std::uint64_t when) {
        if (auto* const p = program(by.over.program)) {
            report(*p, {{ev::key, ev::here, 0}}, when);
            tell(*p, input::Capabilities{.device = kPointer, .kinds = input::kind::pointer});
        }
        by.over = {};
    }
    static std::vector<Event> place_upon(const Participant& by, const Shape& s) {
        const auto [x, y] = place_of(by, s);
        return {{ev::abs, ev::abs_x, axis_of(x - s.at.x, s.at.width)}, {ev::abs, ev::abs_y, axis_of(y - s.at.y, s.at.height)}};
    }
    // What lies beneath the person's pointers may be another, where they did not move.
    void look_beneath() {
        each([&](Participant& by) { if (persons(&by)) moves(by, by.x, by.y, now()); });
    }
    // `by_hand`: it was moved; else what lies beneath it may be another, and only that is told.
    void moves(Participant& by, std::int32_t to_x, std::int32_t to_y, std::uint64_t when, bool by_hand = false) {
        by.pointing = by.pointing || by_hand;
        if (by_hand && &by == &person && by.on) shake.move(by.on->among(to_x, to_y).x, by.on->among(to_x, to_y).y, static_cast<double>(when) / 1e9);
        if (screens.empty() || !by.pointing) return;
        if (draws(by)) damage(*by.on, mark_at(by));
        // Past the edge it is upon the screen beside, where there is one.
        if (screens.size() > 1 && !has(by.on->whole(), to_x, to_y))
            if (auto* const next = screen_at(by.on->among(to_x, to_y)); next && next != by.on) std::tie(to_x, to_y) = next->of(*by.on, to_x, to_y), by.on = next;
        by.x = std::clamp(to_x, 0, by.on->width - 1), by.y = std::clamp(to_y, 0, by.on->height - 1);
        if (draws(by)) damage(*by.on, mark_at(by));
        if (by.hand) return carries(by, when);
        Upon to = by.pressed_on;
        if (!to)
            if (const auto [p, s] = beneath(by); s && within(by, *s) && !p->at_work) to = {p->number, s->display};
        enters(by, to, when);
        tells_place(by, when);
        if (!hosted && &by == &person) below->say(Point{by.on->number, static_cast<std::uint32_t>(by.x), static_cast<std::uint32_t>(by.y)});
    }
    // A pointer comes to lie upon another surface, or upon none; whoever's was in that program is told to have left it.
    void enters(Participant& by, Upon to, std::uint64_t when) {
        if (to == by.over) return;
        leave(by, when);
        if (auto* const p = program(to.program)) {
            each([&](Participant& other) { if (&other != &by && other.over.program == to.program) leave(other, when); });
            by.over = to, by.told_at.clear();
            tell(*p, input::Capabilities{.device = kPointer, .kinds = input::kind::pointer, .display = to.display, .axes = {ev::abs_x, 0, input::kAxisMost, ev::abs_y, 0, input::kAxisMost}});
            report(*p, {{ev::key, ev::here, 1}}, when);
        }
    }
    void tells_place(Participant& by, std::uint64_t when) {
        if (const auto* const s = shape(by.over); s && std::exchange(by.told_at, place_upon(by, *s)) != by.told_at) report(*program(by.over.program), by.told_at, when);
    }
    void pointed(Participant& by, std::uint32_t display, std::span<const Event> events, std::uint64_t when) {
        // Places are told upon a screen: the one the pointer is over or, where another system's windows are the screens and a
        // button holds it, one it has left (openhal §6.11).
        auto* const told = screen(display);
        if (!by.on) by.on = told;
        std::int32_t right = 0, down = 0;
        std::optional<std::int32_t> to_x, to_y;
        std::vector<Event> turns;
        for (const auto& e : events) {
            if (e.type == ev::rel && e.code == ev::rel_x) right += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_y) down += e.value;
            else if (e.type == ev::rel) turns.push_back(e);
            else if (e.type == ev::abs && e.code == ev::abs_x) to_x = pixel_of(e.value, (told ? told : by.on)->width);
            else if (e.type == ev::abs && e.code == ev::abs_y) to_y = pixel_of(e.value, (told ? told : by.on)->height);
        }
        if (told && told != by.on && (to_x || to_y)) {                     // said of the screen it is upon, which `moves` goes from
            const auto [x, y] = told->of(*by.on, by.x, by.y);
            std::tie(to_x, to_y) = by.on->of(*told, to_x.value_or(x), to_y.value_or(y));
        }
        const auto* const holder = &by == &person ? shape(by.typed_to) : nullptr;
        if (holder && holder->holds) {                                     // it stays where it is, and its motion is told alone
            if (to_x) right += *to_x - std::exchange(by.held_x, *to_x);
            if (to_y) down += *to_y - std::exchange(by.held_y, *to_y);
            if (right || down) report(*program(by.typed_to.program), {{ev::rel, ev::rel_x, right}, {ev::rel, ev::rel_y, down}}, when);
        } else if (to_x || to_y || right || down) {
            by.held_x = to_x.value_or(by.x), by.held_y = to_y.value_or(by.y);
            moves(by, to_x.value_or(by.x) + right, to_y.value_or(by.y) + down, when, true);
            by_person = true, pointed_on = by.on, person_x = by.x, person_y = by.y;
        }
        for (const auto& e : events)
            if (e.type == ev::key && e.code == ev::here && e.value == 0 && !by.hand) leave(by, when);
            else if (e.type == ev::key && ((e.code >= ev::left && e.code <= ev::extra) || e.code == ev::touch)) presses(by, e.code == ev::touch ? ev::left : e.code, e.value != 0, when, by_person);
        if (!turns.empty() && !by.over && plane.view() == layout::View::wuxian) {
            double notches = 0;
            for (const auto& e : turns)
                if (e.code == ev::rel_wheel_hi) notches += e.value / 120.0;
            const auto at = by.on->among(by.x, by.y);
            plane.zoom_at(std::pow(1.1, notches), at.x, at.y);
            arranged();
        } else if (!turns.empty() && by.over) report(*program(by.over.program), std::move(turns), when);
    }
    // A finger is told of upon the surface it came down on; one that came down upon what is the desktop's is a hand of its own.
    Upon                        fingers_on;
    std::set<std::int32_t>      fingers;
    std::int32_t                slot { 0 };
    std::optional<std::int32_t> finger;                                    // the slot of that one
    std::tuple<Screen*, std::int32_t, std::int32_t> pointer_was;           // which the pointer does not go with
    // What that one does; the others do nothing meanwhile. `of`: the slot these begin with.
    void carried_by(std::span<const Event> events, std::int32_t of, std::uint64_t when) {
        bool moved = false, gone = false;
        for (const auto& e : events) {
            if (e.type != ev::abs) continue;
            if (e.code == ev::abs_slot) of = e.value;
            else if (of != *finger) continue;
            else if (e.code == ev::abs_tracking) gone = e.value < 0;
            else if (e.code == ev::abs_touch_x) person.x = pixel_of(e.value, person.on->width), moved = true;
            else if (e.code == ev::abs_touch_y) person.y = pixel_of(e.value, person.on->height), moved = true;
        }
        if (moved && person.hand) carries(person, when);
        if (!gone) return;
        if (person.hand) lets_go(person, when);
        std::tie(person.on, person.x, person.y) = pointer_was, finger.reset();
    }
    void touched(const input::Capabilities& device, std::span<const Event> events, std::uint64_t when) {
        const auto value = [&](std::uint16_t code) -> std::optional<std::int32_t> {
            for (const auto& e : events)
                if (e.type == ev::abs && e.code == code) return e.value;
            return std::nullopt;
        };
        auto of = slot;                                                    // the one these begin with
        for (const auto& e : events)
            if (e.type == ev::abs && e.code == ev::abs_slot) slot = e.value;
        if (finger) return carried_by(events, of, when);
        if (!fingers_on) {
            const auto to_x = value(ev::abs_touch_x), to_y = value(ev::abs_touch_y);
            if (!to_x || !to_y || value(ev::abs_tracking).value_or(-1) < 0) return;
            auto& on = screen(device.display) ? *screen(device.display) : *person.on;
            const auto at_x = pixel_of(*to_x, on.width), at_y = pixel_of(*to_y, on.height);
            if (trusted_at(on, at_x, at_y)) {
                person.on = pointed_on = &on, person.x = person_x = at_x, person.y = person_y = at_y, by_person = true;
                return answered(person);
            }
            auto [p, s] = beneath(on, at_x, at_y);
            if (p) uses(*p, person, kPresses);
            s = dismiss(person, p, s);
            if (s) pressed_upon(person, *p, *s);
            // Upon what is the desktop's, a finger does as the pointer does there.
            const auto was = std::tuple{std::exchange(person.on, &on), std::exchange(person.x, at_x), std::exchange(person.y, at_y)};
            if (!person.hand && (s ? takes(person, *p, *s, s, ev::left) : takes_plane(person))) {
                finger = value(ev::abs_slot).value_or(of), pointer_was = was;
                if (person.hand) person.hand->finger = when, person.hand->last = when;
                return;
            }
            std::tie(person.on, person.x, person.y) = was;
            if (!s) return;
            fingers_on = {p->number, s->display};
            tell(*p, input::Capabilities{.device = kFingers, .kinds = input::kind::touch, .display = fingers_on.display, .axes = device.axes});
        }
        const auto* const s = shape(fingers_on);
        const auto* const on = screen(device.display) ? screen(device.display) : person.on;
        const auto        begins = s ? on->of(*s->on, Rect{s->at}) : Rect{};    // the surface, in the pixels of the screen that is touched
        input::Report     to{.device = kFingers, .when = when};
        for (auto e : events) {
            const auto upon = [&](std::int32_t all, std::int32_t from, std::int32_t of) { return axis_of(pixel_of(e.value, all) - from, of); };
            if (e.type == ev::abs && e.code == ev::abs_slot) of = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_tracking) e.value >= 0 ? void(fingers.insert(of)) : void(fingers.erase(of));
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_x) e.value = upon(on->width, begins.x, begins.width);
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_y) e.value = upon(on->height, begins.y, begins.height);
            to.events.push_back(e.packed());
        }
        if (s) tell(*program(fingers_on.program), std::move(to));
        if (fingers.empty()) fingers_on = {};
    }

    void presses(Participant& by, std::uint16_t button, bool down, std::uint64_t when, bool own_hand = false) {
        if (down && by.buttons.empty() && trusted_at(*by.on, by.x, by.y)) {
            if (own_hand && button == ev::left) answered(by);
            return void(by.ignored = button);
        }
        if (!down && std::exchange(by.ignored, by.ignored == button ? 0 : by.ignored) == button) return;
        if (down && by.buttons.empty()) {
            auto [p, s] = beneath(by);
            if (p) uses(*p, by, kPresses);
            s = dismiss(by, p, s);
            if (s) {
                pressed_upon(by, *p, *s);
                if (takes(by, *p, *s, shape(*p, by.over.program == p->number ? by.over.display : s->display), button)) return void(by.buttons.insert(button));
                by.pressed_on = by.over;
            } else if (takes_plane(by)) return void(by.buttons.insert(button));
        }
        down ? void(by.buttons.insert(button)) : void(by.buttons.erase(button));
        if (!down && by.hand && !finger && by.buttons.empty()) return lets_go(by, when);
        if (auto* const p = program(by.over.program)) report(*p, {{ev::key, button, down}}, when);
        if (by.buttons.empty() && std::exchange(by.pressed_on, {})) moves(by, by.x, by.y, when);
    }
    // Who is pressed upon is typed to, but for a list and a tip.
    void pressed_upon(Participant& by, const Program& p, const Shape& s) {
        if (s.as == As::list || s.as == As::tip) return;
        interface_typed = interface_typed && p.run.shell;
        type_to(by, {p.number, s.display});
    }
    // A hand upon what is the desktop's there: a border that a program left to it, a title or an edge (of `framed`).
    bool takes(Participant& by, Program& p, Shape& s, Shape* framed, std::uint16_t button) {
        if (const auto what = area_at(by, s)) return borders(by, p, s, button, *what), true;
        if (!framed || !framed->window || (within(by, *framed) && !(framed->framed && sides_at(by, *framed).any()))) return false;
        return titled(by, p, *framed, button), true;
    }
    // Or upon the plane itself, which goes with the hand.
    bool takes_plane(Participant& by) {
        if (plane.view() != layout::View::wuxian) return false;
        const auto at = by.on->among(by.x, by.y);
        by.hand = Hand{.x = at.x, .y = at.y, .on = by.on};
        return true;
    }
    void titled(Participant& by, Program& p, Shape& s, std::uint16_t button) {
        if (button != ev::left) return;
        const auto sides = sides_at(by, s);
        const auto [x, y] = place_of(by, s);
        if (!sides.any() && y < s.at.y && x >= s.around.x + s.around.width - (s.at.y - s.around.y)) return tell(p, Asked{s.display});
        holds(by, s, sides);
    }
    void holds(Participant& by, const Shape& s, Sides sides) {
        const auto at = by.on->among(by.x, by.y);
        by.hand = Hand{.window = s.window, .x = at.x, .y = at.y, .sides = sides, .from = s.on->among(s.around), .on = s.on};
    }
    // The sides a person has where they press: of a window that may have any size, within some pixels of its edge.
    Sides sides_at(const Participant& by, const Shape& s) const {
        if (!s.window || !resizes(s.window)) return {};
        const auto reach = s.on->pixels(kReach);
        const auto [x, y] = place_of(by, s);
        const auto& r = s.around;
        return {.left = x < r.x + reach, .top = y < r.y + reach / 2, .right = x >= r.x + r.width - reach, .bottom = y >= r.y + r.height - reach};
    }
    // Whether it may have any size and place: it is no part of an arrangement now.
    bool resizes(WindowId id) const {
        const auto workspace = plane.workspace_of(id);
        const auto* const info = workspace ? plane.workspace_info(*workspace) : nullptr;
        return !plane.fullscreen(id) && !plane.maximized(id) && (!info || plane.floating(id) || info->rule == layout::Rule::stack);
    }
    // Where its workspace arranges its windows, one is put as a hand puts it: picked up, and let go over the middle of `at`.
    bool puts(WindowId id, const layout::Rect& at) {
        const auto* const s = window(id).second;
        auto&       on = shows_it(*s);
        const bool  shown = plane.workspace_of(id) == (&on == &first() ? plane.current() : on.workspace);
        if (plane.view() != layout::View::workspace || !shown || plane.fullscreen(id) || plane.maximized(id)) return false;
        upon(on, [&](layout::Point from) {
            const auto was = less(s->place, from), to = less(at, from);
            const auto session = plane.begin_drag(id, was.x + was.width / 2, was.y + was.height / 2);
            const auto typed = plane.focused();
            plane.drop(session, plane.drop_at(session, to.x + to.width / 2, to.y + to.height / 2));
            if (typed) plane.focus(*typed);  // a hand that puts one down goes on in it; who asks for a place alone does not
        });
        return true;
    }
    // It goes to the workspace that another screen shows, to be put down there.
    void moves_to(WindowId id, Screen& on) {
        if (plane.view() != layout::View::workspace) return;
        const int to = &on == &first() ? plane.current() : on.workspace;
        if (plane.workspace_of(id) != to) plane.send_to(id, to), lay();
    }
    std::optional<std::uint32_t> area_at(const Participant& by, const Shape& s) const {
        std::optional<std::uint32_t> found;
        const auto [x, y] = place_of(by, s);
        for (std::size_t i = 0; i + 4 < s.areas.size(); i += 5) {
            const auto at = [&](std::size_t n) { return static_cast<std::int32_t>(s.areas[i + n]); };
            if (has({s.at.x + at(1), s.at.y + at(2), at(3), at(4)}, x, y)) found = s.areas[i];
        }
        return found;
    }
    void borders(Participant& by, Program& p, Shape& s, std::uint16_t button, std::uint32_t what) {
        namespace area = openhal::display::area;
        if (button != ev::left) return;
        if (what == area::close) return tell(p, Asked{s.display});
        if (what == area::move) return holds(by, s, {});
        if (what == area::maximise) return upon(*s.on, [&](layout::Point) { plane.toggle_maximized(s.window); }), arranged();
        if (what == area::put_away) return away(s, true), arranged();
        if (!resizes(s.window)) return;
        holds(by, s, {.left = what == area::top_left || what == area::left || what == area::bottom_left, .top = what >= area::top_left && what <= area::top_right,
                  .right = what >= area::top_right && what <= area::bottom_right, .bottom = what >= area::bottom_right && what <= area::bottom_left});
    }
    // Whether the windows lie along a strip that is longer than the screen: it goes along with a finger.
    bool goes_along(WindowId id) const {
        const auto workspace = plane.workspace_of(id);
        const auto* const info = workspace ? plane.workspace_info(*workspace) : nullptr;
        if (!info || info->rule != layout::Rule::tile || info->flow != layout::Flow::horizontal) return false;
        if (plane.view() != layout::View::workspace || plane.floating(id) || plane.fullscreen(id)) return false;
        for (const auto& [number, p] : programs)
            for (const auto& s : p->shapes)
                if (const auto of = s.on->place(); s.window && plane.workspace_of(s.window) == workspace && !plane.floating(s.window) && (s.place.x < of.x || s.place.x + s.place.width > of.x + of.width)) return true;
        return false;
    }
    void carries(Participant& by, std::uint64_t when) {
        auto&      hand = by.hand;
        const auto [at_x, at_y] = by.on->among(by.x, by.y);
        // A finger along a title at once: the strip goes with it. One that rested there first has picked the window up.
        if (hand->finger && hand->window && !hand->session && !hand->sides.any() && when - *hand->finger < kRests) {
            const auto along = std::abs(at_x - hand->x), aside = std::abs(at_y - hand->y);
            if (std::hypot(along, aside) < 8) return;
            if (along > aside && goes_along(hand->window)) hand->window = 0;
        }
        if (hand->window == 0) {
            const auto along = at_x - std::exchange(hand->x, at_x);
            if (const auto since = static_cast<double>(when - std::exchange(hand->last, when)) / 1e9; hand->finger && since > 0) hand->speed = hand->speed == 0 ? along / since : std::lerp(along / since, hand->speed, std::exp(-since / 0.04));
            const auto aside = at_y - std::exchange(hand->y, at_y);
            upon(*hand->on, [&](layout::Point) { plane.pan(along, aside); });
            return lay(), damage_all();
        }
        if (const auto& sides = hand->sides; sides.any()) {
            auto to = hand->from;
            const auto right = at_x - hand->x, down = at_y - hand->y;
            if (sides.left) to.width = std::max(kLeast, to.width - right), to.x = hand->from.x + hand->from.width - to.width;
            if (sides.top) to.height = std::max(kLeast, to.height - down), to.y = hand->from.y + hand->from.height - to.height;
            if (sides.right) to.width = std::max(kLeast, to.width + right);
            if (sides.bottom) to.height = std::max(kLeast, to.height + down);
            upon(*hand->on, [&](layout::Point from) { plane.place(hand->window, less(to, from)); });
            return lay(), damage_all();
        }
        if (!hand->session && std::hypot(at_x - hand->x, at_y - hand->y) >= 4) hand->session = upon(*hand->on, [&](layout::Point from) { return plane.begin_drag(hand->window, hand->x - from.x, hand->y - from.y); });
        if (hand->session) damage_all();
    }
    void lets_go(Participant& by, std::uint64_t when) {
        const auto done = *std::exchange(by.hand, std::nullopt);
        if (done.finger && done.window == 0 && plane.view() == layout::View::workspace) return lands(*done.on, when - done.last < 100'000'000 ? done.speed : 0);
        if (!done.session) return;
        const auto at = by.on->among(by.x, by.y);
        if (by.on == done.on || plane.view() == layout::View::wuxian)
            upon(*done.on, [&](layout::Point from) { plane.drop(*done.session, plane.drop_at(*done.session, at.x - from.x, at.y - from.y)); });
        else {
            // Upon another screen: into the workspace it shows, where it is let go.
            const auto size = layout::Size{done.from.width, done.from.height};
            moves_to(done.window, *by.on);
            const layout::Rect to{at.x - (done.x - done.from.x), at.y - (done.y - done.from.y), size.width, size.height};
            if (resizes(done.window)) upon(*by.on, [&](layout::Point from) { plane.place(done.window, less(to, from)); });
            else (void)puts(done.window, {at.x - 1, at.y - 1, 2, 2});
            plane.focus(done.window);
        }
        arranged();
    }
    // A strip that a finger let go of comes to rest with a window at the start of the screen: a neighbour, or the one it was at.
    // That one is typed to, where the one typed to is not seen whole.
    void lands(Screen& on, double speed) {
        const auto wide = on.size().width, left = on.at.x;
        upon(on, [&](layout::Point) {
            plane.pan(std::clamp(speed * kGlides, -wide / 2, wide / 2), 0);
            plane.snap_scroll();
        });
        const auto placed = placements();
        const int  workspace = &on == &first() ? plane.current() : on.workspace;
        const auto whole_seen = [&](const layout::Placement& each) { return each.tiled && plane.workspace_of(each.id) == workspace && each.rect.x >= left - 0.5 && each.rect.x + each.rect.width <= left + wide + 0.5; };
        const auto seen = std::ranges::find(placed, plane.focused().value_or(0), &layout::Placement::id);
        if (seen == placed.end() || !whole_seen(*seen))
            if (const auto next = std::ranges::find_if(placed, whole_seen); next != placed.end()) plane.focus(next->id);
        arranged();
    }
    // What popped up goes when who opened it presses elsewhere, or anybody in the same program, but for what they press upon
    // and that is of; that one, where it is now (its neighbours are gone).
    Shape* dismiss(const Participant& by, Program* pressed, Shape* upon) {
        const auto on = upon ? upon->display : 0;
        std::vector<std::pair<Program*, std::uint32_t>> go;
        for (auto& [number, p] : programs) {
            std::set<std::uint32_t> stays;
            if (p.get() == pressed)
                for (const auto* s = upon; s; s = s->of ? shape(*p, s->of) : nullptr) stays.insert(s->display);
            for (const auto& s : p->shapes)
                if (beside(s.as) && !stays.contains(s.display) && (p.get() == pressed || (persons(s.by) ? persons(&by) : s.by == &by))) go.emplace_back(p.get(), s.display);
        }
        for (const auto& [p, display] : go) goes(*p, display, "a person pressed elsewhere");
        return on ? shape(*pressed, on) : nullptr;
    }
    // ── what agents do ───────────────────────────────────────────────

    Participant& participant(const std::string& who) {
        auto& one = others[who];
        if (!one) {
            one = std::make_unique<Participant>(who);
            one->on = &first();
            if (keyboard_layout) one->keyboard.hear(*keyboard_layout);
        }
        return *one;
    }
    // For how long a program is the person's yet: they pressed or wrote in it, or hold something there. Nanoseconds.
    std::uint64_t at_work_for(const Program& p) const {
        const auto presses_in = [&](const Participant& by) { return (!by.buttons.empty() && by.over.program == p.number) || (by.hand && std::ranges::contains(p.shapes, by.hand->window, &Shape::window)); };
        const bool holds = presses_in(person) || std::ranges::any_of(mice, [&](const auto& each) { return presses_in(*each.second); }) || (!person.held.empty() && person.typed_to.program == p.number) || fingers_on.program == p.number;
        const auto when = now();
        return std::max(holds ? kPresses : 0, p.persons_until > when ? p.persons_until - when : 0);
    }
    struct Ends { std::string why; bool person { false }; std::uint64_t again { 0 }; };
    void ends(Doing one, const Ends& how) {
        auto& by = *one.by;
        if (auto* const p = program(one.window.program); p && one.begun) {
            for (const auto button : by.buttons) report(*p, {{ev::key, button, 0}}, now());
            lets_keys_go(*p, by);
            p->at_work = nullptr;
            if (person.typed_to.program == p->number) p->typist = &person, tells_typed(*p);
        }
        for (const auto code : by.held) by.keyboard.strikes(code, 0);
        by.buttons.clear(), by.held.clear(), by.pressed_on = {}, by.does = {}, by.since = now();
        if (acted.size() > 4096) acted.pop_front();
        acted.push_back({.number = one.number, .steps = one.step, .why = how.why, .person = how.person, .again = std::chrono::nanoseconds{how.again}, .window = one.act.window});
        look_beneath();                                             // it may be theirs again
        ++version;
        ring(true);
    }
    // The person comes to a program that an act goes on in.
    void cuts(Program& p) {
        const auto it = std::ranges::find_if(doing, [&](const Doing& one) { return one.begun && one.window.program == p.number; });
        if (it == doing.end()) return;
        auto one = std::move(*it);
        doing.erase(it);
        ends(std::move(one), {"the person came to that window", true, at_work_for(p)});
    }
    // They all are let go: the person has stopped them, or one said it goes.
    void lets_go_of(Participant& by, std::string_view why) {
        while (true) {
            const auto it = std::ranges::find(doing, &by, &Doing::by);
            if (it == doing.end()) break;
            auto one = std::move(*it);
            doing.erase(it);
            ends(std::move(one), {std::string(why)});
        }
        leave(by, now());
        type_to(by, {});
        if (by.pointing && draws(by)) damage(*by.on, mark_at(by));
        if (std::exchange(by.pointing, false)) ++version;
    }
    // Each goes on whose time has come: of one participant one after another, and in one program.
    void go_on() {
        for (auto& [who, one] : others)
            if (one->pointing && one->does.empty() && now() - one->since > kStays && std::ranges::none_of(doing, [&](const Doing& each) { return each.by == one.get(); })) lets_go_of(*one, {});
        for (std::size_t i = 0; i < doing.size();) {
            auto& one = doing[i];
            one.first = std::ranges::none_of(doing | std::views::take(i), [&](const Doing& before) { return before.by == one.by || before.window.program == one.window.program; });
            const auto how = one.first ? goes_on(one) : std::nullopt;
            if (!how) {
                ++i;
                continue;
            }
            auto over = std::move(one);
            doing.erase(doing.begin() + static_cast<std::ptrdiff_t>(i));
            ends(std::move(over), *how);
        }
    }
    // As far as its time has come; how it ended, where it did.
    std::optional<Ends> goes_on(Doing& one) {
        auto* const p = program(one.window.program);
        auto* const s = p ? shape(*p, one.window.display) : nullptr;
        if (!s) return Ends{"that window is gone"};
        auto& by = *one.by;
        if (!one.begun) {
            if (!s->seen) return Ends{"that window is not seen now: it is worked in where it is shown"};
            if (const auto left = at_work_for(*p)) return Ends{"the person is at work in that window", true, left};
            one.begun = true, one.placed = !p->used || p->used == &by, p->at_work = &by, by.pointing = true;
            look_beneath();                                         // the program has one pointer
        }
        while (one.next <= now()) {
            if (one.moments.empty()) {
                if (one.step == one.act.steps.size()) return Ends{};
                const auto& step = one.act.steps[one.step];
                const auto from = by.on->among(by.x, by.y), begins = one.of_screen ? layout::Point{} : s->on->among(s->at.x, s->at.y);
                one.moments = participant::moments(step, from.x - begins.x, from.y - begins.y, printed);
                if (one.moments.empty()) return Ends{"there is no such key"};
                by.does = participant::name_of(step), ++version;
            }
            const auto& moment = one.moments.front();
            const auto  is_done = does(one, *p, *shape(*p, one.window.display), moment);
            if (!is_done) return Ends{is_done.error()};
            if (!*is_done || moment.rests) one.next = now() + static_cast<std::uint64_t>(options.pace.count());
            if (!*is_done) break;
            one.moments.pop_front();
            if (one.moments.empty()) ++one.step, ++by.acts, ++version;
            if (!shape(*p, one.window.display)) break;
        }
        return std::nullopt;
    }
    // One moment of it; false: not yet. Else why it cannot be.
    std::expected<bool, std::string> does(Doing& one, Program& p, Shape& s, const Moment& moment) {
        auto&      by = *one.by;
        const auto when = now();
        const auto in_it = [&](const Upon& upon) { return upon.program == p.number && root(p, upon.display) == &s; };
        const auto typed = [&] {
            type_to(by, in_it(by.typed_to) ? by.typed_to : top_of(p, s));
            return shape(by.typed_to);
        };
        const auto lies = [&]() -> std::expected<bool, std::string> {
            Upon to = by.pressed_on;
            if (!to) {
                const auto* const on = within(p, s, by);
                if (!on) return std::unexpected("nothing that the window draws takes a pointer there: a title and an edge are the desktop's, and a dialog that waits keeps what is behind it");
                to = {p.number, on->display};
            }
            enters(by, to, when), tells_place(by, when);
            return true;
        };
        switch (moment.what) {
        case Moment::What::to:
            by.on = s.on;
            if (one.of_screen) by.x = s.on->pixels(moment.x - s.on->at.x), by.y = s.on->pixels(moment.y - s.on->at.y);
            else by.x = s.on->pixels(moment.x) + s.at.x, by.y = s.on->pixels(moment.y) + s.at.y;
            return lies();
        case Moment::What::button: {
            const auto button = static_cast<std::uint16_t>(moment.code);
            if (!in_it(by.over)) return std::unexpected("your pointer is not in that window: say where first (`point`)");
            if (moment.down) {
                uses(p, by);
                auto* const on = dismiss(by, &p, shape(by.over));
                if (on->as != As::list && on->as != As::tip) type_to(by, by.over);
                by.pressed_on = by.over, one.placed = true, by.buttons.insert(button);
            } else by.buttons.erase(button);
            report(p, {{ev::key, button, moment.down}}, when);
            if (!moment.down && std::exchange(by.pressed_on, {}))
                if (const auto* const on = within(p, s, by)) enters(by, {p.number, on->display}, when), tells_place(by, when);
            return true;
        }
        case Moment::What::scroll:
            if (!in_it(by.over)) return std::unexpected("your pointer is not in that window: say where first (`point`)");
            uses(p, by);
            report(p, {{ev::rel, ev::rel_hwheel_hi, static_cast<std::int32_t>(std::lround(moment.x * 120))}, {ev::rel, ev::rel_wheel_hi, static_cast<std::int32_t>(std::lround(moment.y * -120))}}, when);
            return true;
        case Moment::What::key: {
            const auto* const on = typed();
            const auto        code = static_cast<std::uint16_t>(moment.code);
            const auto [symbol, held] = by.keyboard.strikes(code, moment.down);
            uses(p, by);
            keyed(p, *on, code, moment.down, moment.down ? keys::written(symbol, held) : 0, when);
            moment.down ? void(by.held.insert(code)) : void(by.held.erase(code));
            return true;
        }
        case Moment::What::text: {
            if (!one.placed) return std::unexpected("another has been in that program since you were: say where to write first (`point`, `press`)");
            const auto* const on = typed();
            if (!on->typing.wanted) {
                if (one.until == 0) one.until = when + kWants;
                if (when >= one.until) return std::unexpected("nothing in that window takes text now: press where it does first");
                return false;
            }
            one.until = 0;
            uses(p, by);
            tell(p, Text{on->display, true, moment.text, 0, 0});
            return true;
        }
        }
        return true;
    }
    // Of a window and what lies upon it, the topmost that takes a pointer there.
    static Shape* within(Program& p, const Shape& of, const Participant& by) {
        for (auto& s : p.shapes | std::views::reverse) {
            if (s.as == As::tip || root(p, s.display) != &of || !within(by, s)) continue;
            const bool kept = std::ranges::any_of(p.shapes, [&](const Shape& other) { return other.as == As::modal && other.of == s.display; });
            return kept ? nullptr : &s;
        }
        return nullptr;
    }

    // ── the person's pointer, as what is beneath is told it ──────────

    // What it is now: that of the surface beneath it, as its program says; what a hand does, or would do, to a window; an arrow.
    std::pair<std::string, std::shared_ptr<const PointerDrawn>> pointer_now() {
        if (const auto* const holder = shape(person.typed_to); holder && holder->holds) return {};    // none
        if (person.hand) return {person.hand->sides.any() ? pulls(person.hand->sides) : "grabbing", nullptr};
        // An edge comes before what its program says there, as a press upon it does.
        if (const auto [p, s] = person.pressed_on ? std::pair<Program*, Shape*>{} : beneath(person); s && s->window && s->framed)
            if (const auto sides = sides_at(person, *s); sides.any()) return {pulls(sides), nullptr};
        if (const auto* const s = shape(person.over)) return {s->cursor, s->cursor_drawn};
        return {"default", nullptr};
    }
    static std::string pulls(const Sides& sides) {
        if (sides.top || sides.bottom)
            if (sides.left || sides.right) return sides.top == sides.left ? "nwse-resize" : "nesw-resize";
        return sides.left || sides.right ? "ew-resize" : "ns-resize";
    }
    // Where what is beneath has no pointers by name, one is drawn for the name, at the screen's density.
    std::shared_ptr<const PointerDrawn> drawn_for(const std::string& name) {
        const auto scale = std::max(1u, (person.on->density + 60) / 120);
        auto&      known = pointers_drawn[{name, scale}];
        if (!known) {
            auto drawn = osal::pointer_picture(name, scale);
            known = std::make_shared<const PointerDrawn>(PointerDrawn{++drawn_pointers, drawn.side, drawn.side, drawn.hot_x, drawn.hot_y, std::move(drawn.pixels)});
        }
        return known;
    }
    void shows_pointer() {
        if (screens.empty()) return;
        auto [name, drawn] = pointer_now();
        Desktop::PointerNow now{.version = pointer_is.version, .moved = pointer_is.moved, .name = drawn ? std::string{} : name, .pressed = !person.buttons.empty(),
                                .sought = person.buttons.empty() && shake.shaking(static_cast<double>(link::now()) / 1e9), .screen = person.on->number, .scale = person.on->scale(), .at = person.on->among(person.x, person.y)};
        const bool other = std::tie(now.name, now.pressed, now.sought, now.screen, now.scale) != std::tie(pointer_is.name, pointer_is.pressed, pointer_is.sought, pointer_is.screen, pointer_is.scale);
        if (other || now.at.x != pointer_is.at.x || now.at.y != pointer_is.at.y) {
            now.version += other, ++now.moved;
            if (now.name != pointer_is.name) pointer_waits = std::chrono::steady_clock::now() + kPointerWaits, pointer_known = drawn_pointers;
            pointer_is = std::move(now), ring();
        }
        if (!drawn && !name.empty()) {
            if (const auto own = dressed.find({name, person.on->density}); own != dressed.end()) {
                // The first picture of the way there is on its way from who draws it.
                if (pointer_moves && pointer_said && own->second->number <= pointer_known && std::chrono::steady_clock::now() < pointer_waits) return;
                drawn = own->second;
            } else if (!has_pointers) drawn = drawn_for(name);
        }
        const PointerSaid says{person.on->number, drawn ? std::string{} : name, drawn ? drawn->number : 0};
        if (pointer_said == says) return;
        // It is upon one screen: the one it left has none.
        if (pointer_said && pointer_said->display != says.display && !hosted && screen(pointer_said->display)) below->say(Pointer{.display = pointer_said->display});
        Pointer shows{.display = says.display, .name = says.name};
        if (drawn) {
            // What is beneath may still read the last one, and the one before it.
            auto&      into = pointers_told[++pointer_turn % pointers_told.size()];
            const auto bytes = std::as_bytes(std::span(drawn->pixels));
            if (!room_for(into, bytes.size())) return;
            std::ranges::copy(bytes, into.memory->bytes().begin());
            shows.memory = into.number, shows.width = drawn->width, shows.height = drawn->height, shows.hot_x = drawn->hot_x, shows.hot_y = drawn->hot_y;
        }
        pointer_said = says;
        below->say(shows);
    }
    // Memory of the desktop's own that what is beneath reads, of so many bytes at least.
    bool room_for(Screen::Own& own, std::uint64_t bytes) {
        if (own.memory && own.memory->bytes().size() >= bytes) return true;
        const auto unit = std::max(below->memory_unit(), link::Shared::unit());
        auto       memory = link::Shared::make((bytes + unit - 1) / unit * unit);
        if (!memory) return false;
        if (own.memory) below->say(provider::Forget{own.number});
        own.number = ++owned, own.memory = *std::move(memory);
        below->say(provider::Memory{own.number, own.memory->bytes().size()}, std::span(&own.memory->file(), 1));
        return true;
    }

    // ── the plain picture ────────────────────────────────────────────

    void damage(Screen& on, const Rect& of) {
        for (const auto& each : screens) {
            const auto r = meet(each->of(on, of), each->whole());
            if (none(r)) continue;
            // At another density the edge of what changed may fall within a pixel.
            stale(*each, each.get() == &on ? r : meet({r.x - 1, r.y - 1, r.width + 2, r.height + 2}, each->whole()));
        }
    }
    void damage_all() {
        for (const auto& each : screens) stale(*each, each->whole());
    }
    static void stale(Screen& on, const Rect& r) {
        for (auto& own : on.two) {
            picture::add(own.stale, r);
            if (own.stale.size() > 64) own.stale = {on.whole()};
        }
        on.dirty = true;
    }
    Writes write_ = [this](std::string_view text, std::int32_t high, std::uint32_t colour) { return writes(std::string(text), high, colour); };
    const Written& writes(const std::string& text, std::int32_t high, std::uint32_t colour) {
        auto& known = written[{text, high, colour}];
        if (known.height == 0) known = options.writes ? options.writes(text, high, colour) : small_letters(text, high, colour);
        return known;
    }
    // The arrow of a pointer that the system beneath does not draw: its tip in the top left corner, white within a dark edge.
    static constexpr double kArrowWide = 15, kArrowHigh = 23;
    Written arrow_;
    double  arrow_of { 0 };
    static Rect arrow_at(const Participant& by) {
        const auto scale = by.on->scale();
        return {by.x, by.y, static_cast<std::int32_t>(std::ceil(kArrowWide * scale)), static_cast<std::int32_t>(std::ceil(kArrowHigh * scale))};
    }
    // Whether the desktop draws it itself: not the person's first, which the system beneath has, nor an agent's where the
    // interface is, which shows whose it is and what they do there.
    bool draws(const Participant& by) const {
        if (&by == &person) return false;
        return persons(&by) || by.on != &first() || std::ranges::none_of(programs, [](const auto& each) { return each.second->run.shell; });
    }
    // An agent's name beneath its arrow.
    const Written& name_of(const Participant& by) { return writes(by.who.substr(by.who.rfind(':') + 1), by.on->pixels(13), options.style.ink_focused); }
    Rect name_at(const Participant& by) {
        const auto& name = name_of(by);
        const auto  about = by.on->pixels(4);
        return {by.x + by.on->pixels(10), by.y + by.on->pixels(20), name.width + 2 * about, name.height + 2 * about};
    }
    Rect mark_at(const Participant& by) {
        const auto arrow = arrow_at(by);
        if (persons(&by)) return arrow;
        const auto name = name_at(by);
        return {arrow.x, arrow.y, std::max(arrow.x + arrow.width, name.x + name.width) - arrow.x, std::max(arrow.y + arrow.height, name.y + name.height) - arrow.y};
    }
    void shows_mark(std::vector<picture::Piece>& all, const Participant& by, const Screen& on) {
        if (!by.pointing || by.on != &on || !draws(by)) return;
        const auto put = [&](const Rect& at, const Written& drawn) {
            all.push_back({.at = {at.x, at.y, drawn.width, drawn.height}, .pixels = picture::Pixels{drawn.pixels.data(), static_cast<std::uint32_t>(drawn.width), drawn.width, drawn.height}, .opaque = false});
        };
        if (!persons(&by)) {
            const auto at = name_at(by);
            const auto about = on.pixels(4);
            all.push_back({.at = at, .colour = options.style.title_focused});
            put({at.x + about, at.y + about, 0, 0}, name_of(by));
        }
        put(arrow_at(by), arrow(on.scale()));
    }
    const Written& arrow(double scale) {
        if (arrow_of == scale) return arrow_;
        constexpr std::array<layout::Point, 7> kEdge{{{1, 1}, {1, 18}, {5, 14.2}, {7.8, 20.6}, {10.4, 19.5}, {7.6, 13.2}, {13, 13.2}}};
        const auto wide = static_cast<std::int32_t>(std::ceil(kArrowWide * scale)), high = static_cast<std::int32_t>(std::ceil(kArrowHigh * scale));
        arrow_of = scale, arrow_ = {.pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high)), .width = wide, .height = high};
        constexpr int kParts = 4;                                          // of a pixel, each way
        for (std::int32_t row = 0; row < high; ++row)
            for (std::int32_t column = 0; column < wide; ++column) {
                int within = 0, beside = 0;
                for (int part = 0; part < kParts * kParts; ++part) {
                    const layout::Point at{(column + (part % kParts + 0.5) / kParts) / scale, (row + (part / kParts + 0.5) / kParts) / scale};
                    bool   in = false;
                    double near = 9;
                    for (std::size_t n = 0; n < kEdge.size(); ++n) {
                        const auto from = kEdge[n], to = kEdge[(n + 1) % kEdge.size()];
                        if ((from.y > at.y) != (to.y > at.y) && at.x < (to.x - from.x) * (at.y - from.y) / (to.y - from.y) + from.x) in = !in;
                        const auto along = std::clamp(((at.x - from.x) * (to.x - from.x) + (at.y - from.y) * (to.y - from.y)) / (std::pow(to.x - from.x, 2) + std::pow(to.y - from.y, 2)), 0.0, 1.0);
                        near = std::min(near, std::hypot(at.x - from.x - along * (to.x - from.x), at.y - from.y - along * (to.y - from.y)));
                    }
                    in ? ++within : near < 1 ? ++beside : 0;
                }
                const auto of = [&](int parts) { return static_cast<std::uint32_t>(parts * 255 / (kParts * kParts)); };
                const auto light = of(within), all = of(within + beside);
                arrow_.pixels[static_cast<std::size_t>(row * wide + column)] = all << 24 | light << 16 | light << 8 | light;
            }
        return arrow_;
    }
    // The cross at the end of a title: two strokes, as wide as a thin letter's.
    const Written& close_mark(std::int32_t side) {
        if (cross.width == side && cross_in == options.style.close) return cross;
        cross = {.pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(side) * static_cast<std::size_t>(side)), .width = side, .height = side}, cross_in = options.style.close;
        const double middle = side / 2.0, reach = side * 0.3, half = std::max(0.6, side / 22.0);
        for (std::int32_t row = 0; row < side; ++row)
            for (std::int32_t column = 0; column < side; ++column) {
                const double from_x = std::abs(column + 0.5 - middle), from_y = std::abs(row + 0.5 - middle);
                const double along = std::min((from_x + from_y) / 2, reach);    // both strokes are one, folded into a quarter
                const double there = std::clamp(half + 0.5 - std::hypot(from_x - along, from_y - along), 0.0, 1.0);
                const auto   part = [&](int shift) { return static_cast<std::uint32_t>(std::lround(static_cast<double>(cross_in >> shift & 255) * there)) << shift; };
                cross.pixels[static_cast<std::size_t>(row * side + column)] = part(24) | part(16) | part(8) | part(0);
            }
        return cross;
    }
    static Written small_letters(std::string_view text, std::int32_t high, std::uint32_t colour) {
        const auto size = static_cast<std::uint32_t>(std::max(1, high / 7));
        Written    out{.width = static_cast<std::int32_t>(osal::letters_across(text) * size), .height = static_cast<std::int32_t>(7 * size)};
        out.pixels.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
        osal::letters(text, size, [&](std::uint32_t left, std::uint32_t top, std::uint32_t side) {
            for (auto row = top; row < top + side; ++row)
                std::fill_n(out.pixels.begin() + static_cast<std::ptrdiff_t>(std::size_t{row} * static_cast<std::size_t>(out.width) + left), side, colour);
        });
        return out;
    }
    // The copy of a picture as it is now.
    void reads(Shape& s) {
        if (s.pixels.empty()) s.pixels.assign(static_cast<std::size_t>(s.across) * static_cast<std::size_t>(s.down), 0), s.blocks.clear(), s.unread = {{0, 0, s.across, s.down}};
        for (const auto& r : std::exchange(s.unread, {})) {
            for (auto y = r.y; y < r.y + r.height; ++y) s.rows(r.x, y, std::span(s.pixels).subspan(static_cast<std::size_t>(y) * static_cast<std::size_t>(s.across) + static_cast<std::size_t>(r.x), static_cast<std::size_t>(r.width)));
            if (!s.framed) picture::look_at_blocks(s.blocks, {s.pixels.data(), static_cast<std::uint32_t>(s.across), s.across, s.down}, r);
        }
    }
    std::vector<picture::Piece> pieces(const Screen& on, WindowId alone = 0) {
        if (written.size() > 256) written.clear();                         // between two pictures: a piece of one is read in place
        std::vector<picture::Piece> all{{.at = on.whole(), .colour = plane.view() == layout::View::wuxian ? options.style.ground : options.style.space}};
        if (plane.view() == layout::View::wuxian)
            for (const auto& frame : plane.frames()) all.push_back({.at = on.upon(frame.screen), .colour = options.style.space});
        for (const auto& [p, s] : before() | std::views::reverse) {
            if (const auto* const of = alone ? root(*p, s->display) : nullptr; alone && (!of || of->window != alone)) continue;
            if (!upon_it(*s, on) || (s->on != &on && none(meet(on.of(*s->on, s->around), on.whole())))) continue;
            const auto begins = all.size();
            shows(all, *p, *s);
            if (s->on != &on)                                              // the part of it that another screen has
                for (auto& piece : all | std::views::drop(begins)) moves_piece(piece, *s, on);
        }
        if (alone) return all;
        shows_drop(all, person, on);
        for (const auto& [device, one] : mice) shows_drop(all, *one, on);
        for (const auto* const panel : panels(on))
            all.push_back({.at = rect_of(*panel), .pixels = picture::Pixels{panel->pixels.data(), static_cast<std::uint32_t>(panel->at.width), panel->at.width, panel->at.height}, .opaque = false});
        each([&](const Participant& by) { shows_mark(all, by, on); });
        return all;
    }
    // A piece that was made for one screen as it is upon another: at that one's density, from the copy.
    void moves_piece(picture::Piece& piece, Shape& s, const Screen& on) {
        piece.at = on.of(*s.on, piece.at);
        if (!piece.rows) return;
        reads(s);
        piece.rows = nullptr, piece.pixels = picture::Pixels{s.pixels.data(), static_cast<std::uint32_t>(s.across), s.across, s.down, nullptr};
    }
    // Where what the person holds goes when they let it go.
    void shows_drop(std::vector<picture::Piece>& all, const Participant& by, const Screen& on) {
        if (!by.hand || !by.hand->session) return;
        const auto& hand = *by.hand;
        const auto  at = by.on->among(by.x, by.y);
        const auto box = [&](const layout::Rect& r) { all.push_back({.at = on.upon(r), .colour = kDrop, .opaque = false}); };
        if (by.on != hand.on && plane.view() == layout::View::workspace) return box({at.x - (hand.x - hand.from.x), at.y - (hand.y - hand.from.y), hand.from.width, hand.from.height});
        upon(*hand.on, [&](layout::Point from) {
            const auto preview = plane.preview(*hand.session, plane.drop_at(*hand.session, at.x - from.x, at.y - from.y));
            for (const auto& r : {preview.box, preview.half, preview.target, preview.line})
                if (r) box({r->x + from.x, r->y + from.y, r->width, r->height});
        });
    }
    void shows(std::vector<picture::Piece>& all, const Program& p, Shape& s) {
        const auto title = Rect{s.around.x, s.around.y, s.around.width, s.at.y - s.around.y};
        if (s.window && title.height > 0) {
            const bool on = person.typed_to.program == p.number && plane.focused() == s.window;
            all.push_back({.at = title, .colour = on ? options.style.title_focused : options.style.title, .opacity = s.opacity});
            const auto inset = title.height / 4;
            const auto name = p.run.confined.empty() ? s.title : std::format("[{}] {}", p.run.confined, s.title);
            const auto& text = writes(name, title.height - 2 * inset, on ? options.style.ink_focused : options.style.ink);
            const Rect  room{title.x + inset, title.y + (title.height - text.height) / 2, std::max(0, std::min(text.width, title.width - title.height - 2 * inset)), text.height};
            all.push_back({.at = room, .pixels = picture::Pixels{text.pixels.data(), static_cast<std::uint32_t>(text.width), room.width, text.height}, .opaque = false, .opacity = s.opacity});
            const auto& mark = close_mark(title.height - 2 * inset);
            all.push_back({.at = {title.x + title.width - title.height + inset, title.y + inset, mark.width, mark.height}, .pixels = picture::Pixels{mark.pixels.data(), static_cast<std::uint32_t>(mark.width), mark.width, mark.height}, .opaque = false, .opacity = s.opacity});
        } else if (!s.window && s.framed) all.push_back({.at = s.around, .colour = options.style.edge});
        if (none(s.at)) return;
        if (!s.rows) return s.layer == Shape::Layer::windows ? all.push_back({.at = s.at, .colour = kNothing, .opacity = s.opacity}) : void();
        if (s.last.whole && s.framed && s.opacity >= 1 && s.at.width == s.across && s.at.height == s.down) return void(all.push_back({.at = s.at, .rows = &s.rows}));
        reads(s);
        all.push_back({.at = s.at, .colour = s.layer == Shape::Layer::windows ? kNothing : 0, .pixels = picture::Pixels{s.pixels.data(), static_cast<std::uint32_t>(s.across), s.across, s.down, s.framed ? nullptr : s.blocks.data()}, .opaque = s.framed, .opacity = s.opacity});
    }
    // Each screen by itself: one that has not shown its last picture yet holds up no other.
    void compose() {
        shows_pointer();                                                   // whatever was done, it may be another
        for (const auto& each : screens) compose(*each);
    }
    void compose(Screen& on) {
        if (!on.dirty || on.flight || on.width == 0) return;
        on.dirty = false;
        Screen::Flight next{.number = ++on.frames, .of = {}};
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes)
                if (s.waits && s.seen && s.on == &on) next.of.emplace_back(number, s.display, *std::exchange(s.waits, std::nullopt));
        auto&      into = on.two[on.draws];
        const auto stride = static_cast<std::uint32_t>(on.width) * 4;
        const auto bytes = std::uint64_t{stride} * static_cast<std::uint32_t>(on.height);
        if (!into.memory || into.memory->bytes().size() < bytes || into.width != on.width) {
            if (!room_for(into, bytes)) return;
            into.width = on.width, into.stale = {on.whole()};
        }
        const auto all = pieces(on);
        for (const auto& r : into.stale) picture::draw(all, reinterpret_cast<std::uint32_t*>(into.memory->bytes().data()), on.width, r, &on.together);
        Frame f{.display = on.number, .number = next.number, .memory = into.number, .stride = stride, .width = static_cast<std::uint32_t>(on.width), .height = static_cast<std::uint32_t>(on.height)};
        f.changed = packed(into.stale);
        into.stale.clear();
        on.draws = 1 - on.draws;
        on.flight = std::move(next);
        below->say(f);
    }

    std::vector<Facts::Surface> surfaces_of(Program& p, const Shape& window) const {
        constexpr std::array<std::string_view, 6> kNames{"window", "dialog", "modal", "menu", "list", "tip"};
        std::vector<Facts::Surface> all;
        for (const auto& s : p.shapes)
            if (root(p, s.display) == &window)
                all.push_back({.surface = s.display - kAskedFor, .as = std::string(kNames[static_cast<std::size_t>(s.as)]), .title = s.title, .at = s.on->among(s.at), .typed_to = typed_in(p, s)});
        return all;
    }

    // ── asked by others ──────────────────────────────────────────────

    // Something of a window or of the plane is done, and what follows from it.
    bool does(WindowId id, auto&& act) {
        const Holding held{*this};
        const auto [p, s] = window(id);
        if (!s) return false;
        act(*p, *s);
        arranged();
        ring();
        return true;
    }
    bool does(auto&& act) {
        const Holding held{*this};
        if (!act()) return false;
        arranged();
        ring();
        return true;
    }
};

namespace {

// One program's place upon the desktop, as osal's rules ask for it.
template <class State>
class Place final : public osal::Stage {
public:
    Place(State& of, std::uint64_t program) : of_{of}, program_{program} {}
    ~Place() override {
        const typename State::Holding held{of_};
        auto* const p = of_.program(program_);
        if (!p) return;
        while (!p->shapes.empty()) of_.goes(*p, p->shapes.back().display, "its program is gone");
        of_.forgets(program_);
        if (p->run.shell) of_.dressed.clear(), of_.pointer_moves = false, of_.presented.clear(), of_.waiting.clear(), of_.draws_ways = of_.interface_typed = false, of_.kept = {}, of_.arranged();                // what it was moving is where it is
        p->woken = {}, p->out.clear(), p->over = true;
        ++of_.version;
        of_.ring();
    }
    std::vector<std::string> parts() const override {
        std::vector<std::string> all;
        for (const auto each : {part::hosted, part::pointers, part::text, part::exchange, input::part::input, input::part::layout}) all.emplace_back(each);
        if (of_.drops) all.emplace_back(part::drop);
        return all;
    }
    std::uint64_t memory_unit() const override { return of_.below->memory_unit(); }
    bool say(const openhal::display::Message& message, std::span<const link::Held> handles) override {
        const typename State::Holding held{of_};
        auto* const p = of_.program(program_);
        if (!p || of_.ended) return false;
        std::visit([&]<class M>(const M& each) {
            if constexpr (requires { of_.take(*p, each, handles); }) of_.take(*p, each, handles);
        }, message);
        of_.compose();
        return true;
    }
    std::optional<openhal::display::Message> hear(std::vector<link::Held>& handles) override {
        const typename State::Holding held{of_};
        auto* const p = of_.program(program_);
        if (!p || p->out.empty()) return std::nullopt;
        auto [next, with] = std::move(p->out.front());
        p->out.pop_front();
        handles = std::move(with);
        return std::move(next);
    }
    bool over() const override {
        const std::lock_guard held{of_.mutex};
        const auto* const p = of_.program(program_);
        return !p || (of_.ended && p->out.empty());
    }

private:
    State&        of_;
    std::uint64_t program_;
};

}  // namespace

Desktop::Desktop(std::unique_ptr<State> state) : state_{std::move(state)} {}

std::expected<std::unique_ptr<Desktop>, std::string> Desktop::upon(const osal::Raise& display, Options options) {
    auto state = std::make_unique<State>(std::move(options));
    auto below = display([of = state.get()] { of->ring(); });
    if (!below) return std::unexpected(below.error());
    state->below = *std::move(below);
    const auto parts = state->below->parts();
    const auto has = [&](std::string_view part) { return std::ranges::contains(parts, part); };
    if (!has(input::part::input)) return std::unexpected("the displays' provider gives no input");
    state->hosted = has(part::hosted), state->exchanges = has(part::exchange), state->methods = has(part::text);
    state->drops = has(part::drop), state->has_pointers = has(part::pointers);
    state->wanted = state->options.screens_at, state->wanted_first = state->options.first_screen;
    if (!state->hosted && !has(part::display)) return std::unexpected("the displays' provider has none to be asked for and none to be taken");
    if (state->hosted) {
        const auto& o = state->options;
        for (std::uint32_t n = 0; n < std::clamp(o.screens, 1u, 8u); ++n) {
            state->known[kAskedFor + 1 + n] = {.kind = openhal::Kind::Display, .id = std::format("window-{}", n + 1), .name = {}, .vendor = {}, .traits = {}};
            state->below->say(Open{.display = kAskedFor + 1 + n, .title = n ? std::format("{} {}", o.title, n + 1) : o.title, .width = o.width, .height = o.height});
        }
    }
    auto desktop = std::unique_ptr<Desktop>(new Desktop{std::move(state)});
    // It is there once it has a size.
    for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds{10}; desktop->state_->screens.empty();) {
        if (!desktop->turn(std::chrono::milliseconds{100}) || std::chrono::steady_clock::now() > until) return std::unexpected("no display came");
    }
    return desktop;
}

namespace {

// A name in a directory, as openkal says one.
struct Named {
    link::Held  directory;
    std::string name;
    kal_place   place() const { return kal::conn::at(kal_dir{directory.directory()}, name.data(), name.size()); }
};
std::optional<Named> named(const std::filesystem::path& path) {
    const auto directory = std::filesystem::absolute(path).parent_path().generic_string();
    const auto at        = kal::fs::locate(directory.data(), directory.size());
    const auto rest      = at.rest >= directory.size() ? std::string_view{"."} : std::string_view{directory}.substr(at.rest);
    kal_dir    in{};
    if (at.base.h == 0 || kal_fs_open_dir(at.base, rest.data(), rest.size(), &in) != kal_ok) return std::nullopt;
    return Named{link::Held{kal_handle{kal::kind::dir, in.h}}, path.filename().generic_string()};
}

}  // namespace

std::expected<void, std::string> Desktop::listen(const std::filesystem::path& path, Run run) {
    const auto at = named(path);
    if (!at) return std::unexpected(std::format("there is no directory for `{}`", path.generic_string()));
    if (link::meet(path.generic_string())) return std::unexpected(std::format("somebody listens at `{}`", path.generic_string()));
    const auto place = at->place();
    // A name left behind by one that has ended is nobody's.
    (void)kal_fs_remove(kal_dir{at->directory.directory()}, at->name.data(), at->name.size());
    kal_listener listener{};
    if (kal_conn_listen(kal::conn::messages_with_handles.bits, &place, &listener) != kal_ok) return std::unexpected(std::format("nobody can listen at `{}`", path.generic_string()));
    link::Held waited{kal_handle{kal::kind::listener, listener.h}};
    auto       made = std::make_unique<State::Listens>(path.generic_string(), run);
    if (kal_event_open(&made->waits) != kal_ok) return std::unexpected("nothing can be waited for here");
    made->thread = std::jthread{[this, run = std::move(run), held = std::move(waited), listener, waits = made->waits] {
        constexpr auto kComes = State::kComes, kLeaves = State::kLeaves;
        kal_completion done{.size = sizeof(kal_completion)};
        const auto     next = [&] { return kal_event_wait(waits, &done, 1, ~std::uint64_t{0}) == 1; };
        for (;;) {
            if (kal_event_accept(waits, listener, kComes) != kal_ok || !next()) return;
            if (done.tag == kLeaves) {
                kal_event_cancel(waits, kComes);
                if (next() && done.tag == kComes && done.result == 0) link::End{done.word};    // who came just then is not taken in
                return;
            }
            if (done.result != 0) return;
            admit(std::make_shared<link::End>(done.word), run);
        }
    }};
    const State::Holding held{*state_};
    state_->listens.push_back(std::move(made));
    ++state_->version;
    return {};
}

bool Desktop::listens_no_more(const std::filesystem::path& path) {
    std::unique_ptr<State::Listens> gone;
    {
        const State::Holding held{*state_};
        const auto found = std::ranges::find(state_->listens, path.generic_string(), &State::Listens::path);
        if (found == state_->listens.end()) return false;
        gone = std::move(*found);
        state_->listens.erase(found);
        ++state_->version;
    }
    const auto left = std::move(gone->path);
    gone.reset();
    if (const auto at = named(path)) (void)kal_fs_remove(kal_dir{at->directory.directory()}, at->name.data(), at->name.size());
    return true;
}

Desktop::~Desktop() {
    for (;;) {
        std::string path;
        {
            const std::lock_guard held{state_->mutex};
            if (state_->listens.empty()) break;
            path = state_->listens.back()->path;
        }
        listens_no_more(path);
    }
    std::vector<std::unique_ptr<Program>> all;
    {
        const std::lock_guard held{state_->mutex};
        state_->ended = true;
        for (auto& [number, p] : state_->programs) p->end->shut();
    }
    // Each conversation ends by itself now; its place takes the lock as it goes.
    for (;;) {
        std::jthread thread;
        {
            const std::lock_guard held{state_->mutex};
            const auto one = std::ranges::find_if(state_->programs, [](const auto& each) { return each.second->serves.joinable(); });
            if (one == state_->programs.end()) break;
            thread = std::move(one->second->serves);
        }
    }
    // Whoever rings is let go before the bell is.
    state_->below.reset();
}

std::uint64_t Desktop::admit(std::shared_ptr<osal::link::End> program, Run run) {
    auto& state = *state_;
    const State::Holding held{state};
    const auto number = ++state.runs;
    auto made = std::make_unique<Program>();
    made->number = number, made->run = std::move(run), made->end = program;
    made->readers = std::make_shared<osal::Readers>([&state] {
        const std::lock_guard other{state.mutex};
        ++state.version;
        state.ring();
    });
    if (state.keyboard_layout) State::tell(*made, *state.keyboard_layout);
    State::tell(*made, input::Capabilities{.device = kKeyboard, .kinds = input::kind::keyboard});
    State::tell(*made, state.looks());
    if (state.person.clipboard) State::tell(*made, state.offer_of(*state.person.clipboard)), made->offered = state.person.clipboard->number;
    auto& kept = *(state.programs[number] = std::move(made));
    kept.serves = std::jthread([&state, number, program = std::move(program), manner = osal::Manner{.confined = kept.run.confined, .parts = {}, .readers = kept.readers}]() mutable {
        osal::serve(std::move(program), [&state, number](std::function<void()> woken) -> std::expected<std::unique_ptr<osal::Stage>, std::string> {
            const std::lock_guard held{state.mutex};
            auto* const p = state.program(number);
            if (!p) return std::unexpected("the desktop is gone");
            p->woken = std::move(woken);
            return std::make_unique<Place<State>>(state, number);
        }, manner);
        // Nothing serves it any more, whether or not it ever had a place.
        const std::lock_guard held{state.mutex};
        if (auto* const p = state.program(number)) p->over = true;
        ++state.version;
        state.ring();
    });
    ++state.version;
    return number;
}

std::expected<std::shared_ptr<osal::link::End>, std::string> Desktop::read(std::uint64_t run, std::string who, opensal::surface::May most) {
    std::shared_ptr<osal::Readers> readers;
    {
        const std::lock_guard held{state_->mutex};
        if (const auto* const p = state_->program(run); p && !p->over) readers = p->readers;
    }
    if (!readers) return std::unexpected("no program of this number is here");
    return readers->bring(std::move(who), most);
}

std::optional<std::uint64_t> Desktop::interface() const {
    const std::lock_guard held{state_->mutex};
    for (const auto& [number, p] : state_->programs)
        if (p->run.shell && !p->over) return number;
    return std::nullopt;
}

bool Desktop::dismiss(std::uint64_t run) {
    const std::lock_guard held{state_->mutex};
    auto* const p = state_->program(run);
    if (!p || p->over) return false;
    // With its reason: a program whose desktop is merely gone looks for it again.
    p->end->send(opensal::surface::encode(provider::Ended{"the desktop shows it no longer"}));
    p->end->shut();
    return true;
}

bool Desktop::turn(std::chrono::nanoseconds most) {
    auto& state = *state_;
    {
        {
            const std::lock_guard held{state.mutex};
            const auto until = [&](std::chrono::steady_clock::time_point then) { most = std::clamp(std::chrono::nanoseconds{then - std::chrono::steady_clock::now()}, std::chrono::nanoseconds{0}, most); };
            if (state.pointer_moves && state.pointer_waits > std::chrono::steady_clock::now()) until(state.pointer_waits);
            if (state.pointer_is.sought) most = std::min<std::chrono::nanoseconds>(most, std::chrono::milliseconds{50});
            for (const auto& w : state.waiting) most = std::clamp(std::chrono::nanoseconds{w.until - std::chrono::steady_clock::now()}, std::chrono::nanoseconds{0}, most);
            for (const auto& one : state.doing)
                if (one.first) most = std::clamp(std::chrono::nanoseconds{static_cast<std::int64_t>(one.next - now())}, std::chrono::nanoseconds{0}, most);
        }
        std::unique_lock held{state.mutex_of_bell};
        state.rung.wait_for(held, most, [&] { return state.bell; });
        state.bell = false, state.woken = false;
    }
    std::vector<std::unique_ptr<Program>> gone;
    {
        const State::Holding held{state};
        state.listen();
        state.waited();
        state.go_on();
        state.compose();
        for (auto it = state.programs.begin(); it != state.programs.end();)
            if (it->second->over && it->second->shapes.empty()) gone.push_back(std::move(it->second)), it = state.programs.erase(it);
            else ++it;
    }
    gone.clear();                                                          // their threads are joined without the lock
    const std::lock_guard held{state.mutex};
    return !state.ended && !state.below->over();
}

void Desktop::wake() { state_->ring(true); }

std::uint64_t Desktop::version() const {
    const std::lock_guard held{state_->mutex};
    return state_->version;
}

Facts Desktop::facts() const {
    auto& state = *state_;
    const std::lock_guard held{state.mutex};
    Facts out{.version = state.version, .view = std::string(openwx::name(state.plane.view())), .camera = state.plane.camera(), .screen = {}, .trusted = {}, .dark = state.dark_, .stopped = state.own_words.stopped, .waiting = state.own_words.questions.size(), .log = state.logged, .remarks = state.remarks, .look_at = state.look_at, .participants = {}, .workspaces = {}, .windows = {}, .programs = {}, .places = {}};
    for (const auto& each : state.listens) out.places.push_back({each->path, each->run});
    for (const auto& [who, one] : state.others) {
        if (!one->pointing) continue;
        auto* const       p = state.program(one->over.program);
        const auto* const on = p ? State::root(*p, one->over.display) : nullptr;
        out.participants.push_back({.who = who, .x = one->on->among(one->x, one->y).x, .y = one->on->among(one->x, one->y).y, .window = on ? on->window : 0, .does = std::string(one->does), .acts = one->acts});
    }
    const auto screen = out.screen = state.first().size();
    if (const auto& strip = state.first().strip; !strip.pixels.empty()) out.trusted = state.first().among(State::rect_of(strip));
    for (const auto& each : state.screens)
        out.screens.push_back({.number = each->number, .id = each->id, .name = each->name, .at = each->place(), .density = each->scale(), .refresh = each->refresh / 1000.0, .workspace = each == state.screens.front() ? state.plane.current() : each->workspace});
    const auto frames = state.plane.view() == layout::View::wuxian ? state.plane.frames() : std::vector<layout::Frame>{};
    for (const auto id : state.plane.workspaces()) {
        const auto* const info = state.plane.workspace_info(id);
        if (!info) continue;
        const auto frame = std::ranges::find(frames, id, &layout::Frame::id);
        const auto shown = std::ranges::find(out.screens, id, &Facts::Screen::workspace);
        out.workspaces.push_back({.id = id, .name = info->name, .rule = std::string(openwx::name(info->rule)), .at = frame != frames.end() ? frame->screen : shown != out.screens.end() ? shown->at : layout::Rect{0, 0, screen.width, screen.height},
                                  .windows = state.plane.windows_in(id).size(), .current = id == state.plane.current(), .screen = frames.empty() && shown != out.screens.end() ? shown->number : 0});
    }
    for (const auto& [number, p] : state.programs) {
        if (p->run.shell) continue;                                        // it is no program of a person's
        out.programs.push_back({.run = number, .name = p->run.name, .actor = p->run.actor, .confined = p->run.confined, .speaks = p->readers->speaks().protocol});
        for (const auto& s : p->shapes)
            if (s.window)
                out.windows.push_back({.id = s.window, .run = number, .title = s.title, .workspace = state.plane.workspace_of(s.window).value_or(0), .screen = s.shown ? s.on->number : 0, .at = s.place,
                                       .width = s.logical_width, .height = s.logical_height, .shown = s.shown, .focused = state.plane.focused() == s.window,
                                       .floating = state.plane.floating(s.window), .maximized = state.plane.maximized(s.window), .fullscreen = state.plane.fullscreen(s.window),
                                       .put_away = (s.flags & dis::put_away) != 0, .held = state.holds_it(s.window), .frames = s.frames, .surfaces = state.surfaces_of(*p, s)});
    }
    std::ranges::sort(out.windows, {}, &Facts::Window::id);
    return out;
}

bool Desktop::focus(WindowId window) {
    const State::Holding held{*state_};
    if (!state_->window(window).second) return false;
    state_->reveal(window);
    state_->ring();
    return true;
}
bool Desktop::close(WindowId window) {
    const State::Holding held{*state_};
    const auto [p, s] = state_->window(window);
    if (!s) return false;
    state_->tell(*p, Asked{s->display});
    return true;
}
bool Desktop::put_away(WindowId window, bool away) {
    return state_->does(window, [&](Program&, Shape& s) { state_->away(s, away); });
}
bool Desktop::move_to(WindowId window, int workspace) {
    return state_->does(window, [&](Program&, Shape&) { workspace > 0 ? state_->plane.send_to(window, workspace) : state_->plane.to_wuxian(window); });
}
bool Desktop::maximize(WindowId window, bool on) {
    return state_->does(window, [&](Program&, Shape& s) {
        if (state_->plane.maximized(window) != on) state_->upon(state_->shows_it(s), [&](layout::Point) { state_->plane.toggle_maximized(window); });
    });
}
bool Desktop::place(WindowId window, const layout::Rect& at) {
    const State::Holding held{*state_};
    if (!state_->window(window).second || at.width < 1 || at.height < 1) return false;
    if (auto* const on = state_->screen_at(at.centre()); on && state_->window(window).second->shown && on != state_->window(window).second->on) state_->moves_to(window, *on);
    if (state_->resizes(window)) state_->upon(state_->shows_it(*state_->window(window).second), [&](layout::Point from) { state_->plane.place(window, State::less(at, from)); });
    else if (!state_->puts(window, at)) return false;
    state_->arranged();
    state_->ring();
    return true;
}
bool Desktop::fullscreen(WindowId window, bool on) {
    return state_->does(window, [&](Program&, Shape& s) { state_->upon(state_->shows_it(s), [&](layout::Point) { state_->plane.set_fullscreen(window, on); }); });
}
bool Desktop::show(int workspace, std::uint32_t screen) {
    return state_->does([&] {
        auto* const on = screen ? state_->screen(screen) : &state_->first();
        return on && workspace >= 1 && workspace <= state_->options.layout.max_workspaces && (state_->shows(workspace, *on), true);
    });
}
bool Desktop::put_screen(std::uint32_t screen, std::optional<layout::Point> at, bool first) {
    const State::Holding held{*state_};
    auto& state = *state_;
    auto* const on = state.screen(screen);
    if (!on || (!at && !first)) return false;
    // All of them stay where they are, but for this one.
    for (const auto& each : state.screens) state.wanted[each->id] = each->at;
    if (at) state.wanted[on->id] = *at;
    if (first) state.wanted_first = on->id;
    state.screens_are_other();
    for (const auto& each : state.screens) state.wanted[each->id] = each->at;
    state.damage_all();
    state.ring();
    return true;
}
bool Desktop::step_back(bool wuxian) {
    return state_->does([&] {
        const auto to = wuxian ? layout::View::wuxian : layout::View::workspace;
        return state_->plane.view() != to && (state_->plane.set_view(to), true);
    });
}
bool Desktop::show_all() {
    return state_->does([&] { return state_->plane.set_view(layout::View::wuxian), state_->plane.show_all(), true; });
}
bool Desktop::look(const layout::Camera& camera) {
    return state_->does([&] { return state_->plane.look(camera), true; });
}
bool Desktop::dark(bool on) {
    return state_->does([&] {
        if (std::exchange(state_->dark_, on) == on) return false;
        for (auto& [number, p] : state_->programs) State::tell(*p, state_->looks());    // each draws itself so
        return state_->tells_again(), true;
    });
}
bool Desktop::rename(int workspace, std::string name) {
    return state_->does([&] { return state_->plane.workspace_info(workspace) && (state_->plane.rename(workspace, std::move(name)), true); });
}
bool Desktop::rule(int workspace, layout::Rule rule) {
    return state_->does([&] { return state_->plane.workspace_info(workspace) && (state_->plane.set_rule(workspace, rule), true); });
}

void Desktop::points(double x, double y) {
    const State::Holding held{*state_};
    state_->by_person = false;
    const auto& on = *state_->person.on;
    state_->moves(state_->person, on.pixels(x - on.at.x), on.pixels(y - on.at.y), now(), true);
    state_->compose();
}
void Desktop::presses(std::uint32_t button, bool down) {
    const State::Holding held{*state_};
    state_->presses(state_->person, static_cast<std::uint16_t>(button), down, now());
    state_->compose();
}
void Desktop::strikes(std::uint32_t code, bool down) {
    const State::Holding held{*state_};
    state_->typed(static_cast<std::uint16_t>(code), down ? 1 : 0, now());
    state_->compose();
}

void Desktop::present(std::uint64_t version, std::span<const Presented> windows) {
    const State::Holding held{*state_};
    const bool there = std::ranges::any_of(state_->programs, [](const auto& each) { return each.second->run.shell && !each.second->over; });
    state_->draws_ways = there;
    state_->presented.assign(windows.begin(), there ? windows.end() : windows.begin());
    std::erase_if(state_->waiting, [&](const State::Waits& w) { return !there || w.version <= version; });
    // A step of the way is nothing new to know; that it is over, once.
    const auto known = state_->version;
    state_->lay();
    if (!state_->presented.empty()) state_->version = known;
    state_->ring();
}
void Desktop::type_to_interface(bool on) {
    const State::Holding held{*state_};
    state_->interface_typed = on;
    state_->follow_focus();
}
void Desktop::room(const layout::Insets& kept) {
    const State::Holding held{*state_};
    state_->kept = kept, state_->tells_again();
    state_->arranged();
    state_->ring();
}
void Desktop::look_at(std::vector<Facts::LookAt> all) {
    const std::lock_guard held{state_->mutex};
    if (state_->look_at == all) return;
    state_->look_at = std::move(all);
    ++state_->version;
    state_->ring();
}

void Desktop::trusted(Trusted says) {
    const State::Holding held{*state_};
    if (says == state_->own_words) return;
    const auto first = [](const Trusted& of) { return of.questions.empty() ? 0 : of.questions.front().number; };
    if (first(says) != first(state_->own_words)) state_->asked_at = std::chrono::steady_clock::now();
    if (says.stopped != state_->own_words.stopped || says.questions.size() != state_->own_words.questions.size()) ++state_->version;
    const bool stops = says.stopped && !state_->own_words.stopped;
    state_->own_words = std::move(says);
    if (stops)
        for (auto& [who, one] : state_->others) state_->lets_go_of(*one, "the person has stopped the agents");
    state_->tells_again();
    state_->look_beneath();
    state_->ring();
}
std::vector<Said> Desktop::said() {
    const State::Holding held{*state_};
    return std::exchange(state_->answers, {});
}
void Desktop::logged(std::uint64_t last, std::uint64_t remarks) {
    const State::Holding held{*state_};
    if (last == state_->logged && remarks == state_->remarks) return;
    state_->logged = last, state_->remarks = remarks, ++state_->version;
    state_->ring();
}
Desktop::Pointed Desktop::pointed() const {
    auto& state = *state_;
    const std::lock_guard held{state.mutex};
    const auto& on = state.pointed_on ? *state.pointed_on : *state.person.on;
    const auto [p, s] = state.beneath(on, state.person_x, state.person_y);
    Pointed out{.typed_to = state.plane.focused().value_or(0)};
    const auto* const window = s ? State::root(*p, s->display) : nullptr;
    const bool upon = window && window->window;
    if (upon) out.window = window->window, out.surface = s->display;
    const auto at = on.among(state.person_x, state.person_y), from = upon ? s->on->among(s->at.x, s->at.y) : layout::Point{};
    out.x = at.x - from.x, out.y = at.y - from.y;
    return out;
}
void Desktop::style(const Style& style) {
    const State::Holding held{*state_};
    state_->options.style = style, state_->written.clear(), state_->tells_again();
    state_->damage_all();
    state_->ring();
}

bool Desktop::pointers(double scale, std::vector<PointerPicture> pictures, bool whole, bool moves) {
    if (std::ranges::any_of(pictures, [](const PointerPicture& each) {
            return each.name.empty() || each.width == 0 || each.height == 0 || each.width > kMostPointer || each.height > kMostPointer || each.hot_x >= each.width || each.hot_y >= each.height || each.pixels.size() != std::size_t{each.width} * each.height;
        })) return false;
    const State::Holding held{*state_};
    const auto density = static_cast<std::uint32_t>(std::lround(std::clamp(scale, 0.5, 8.0) * kDensity));
    if (whole) state_->dressed.clear();
    state_->pointer_moves = moves;
    for (auto& each : pictures)
        state_->dressed.insert_or_assign(std::pair{std::move(each.name), density}, std::make_shared<const PointerDrawn>(PointerDrawn{++state_->drawn_pointers, each.width, each.height, each.hot_x, each.hot_y, std::move(each.pixels)}));
    state_->shows_pointer();
    return true;
}
Desktop::PointerNow Desktop::pointer() const {
    const std::lock_guard held{state_->mutex};
    return state_->pointer_is;
}

Style Desktop::style() const {
    const std::lock_guard held{state_->mutex};
    return state_->options.style;
}

void Desktop::writes(std::string_view text) {
    const State::Holding held{*state_};
    state_->on(Text{state_->first().number, true, std::string(text), 0, 0});
}

std::uint64_t Desktop::act(Act does) {
    auto& state = *state_;
    const State::Holding held{state};
    const auto  number = ++state.acts;
    auto&       by = state.participant(does.who);
    const auto  refuses = [&](std::string why) { state.acted.push_back({.number = number, .why = std::move(why), .window = does.window}), state.ring(true); };
    std::pair<Program*, Shape*> in = state.window(does.window);
    const bool  of_screen = does.window == 0;
    if (of_screen) {
        const auto* const first = does.steps.empty() ? nullptr : std::get_if<Act::Point>(&does.steps.front());
        if (!first) return refuses("say in which window, or begin with where upon the screen (`point`)"), number;
        in = state.beneath({first->x, first->y});
        if (in.second) in.second = State::root(*in.first, in.second->display);
        if (!in.second) return refuses("no program draws there: what is the desktop's own is done by its operations"), number;
        does.window = in.second->window;
    }
    if (!in.second) return refuses("there is no such window"), number;
    if (state.own_words.stopped) return refuses("the person has stopped the agents"), number;
    const Upon window{in.first->number, in.second->display};
    state.doing.push_back({.number = number, .act = std::move(does), .by = &by, .window = window, .of_screen = of_screen});
    state.go_on();
    state.ring();
    return number;
}
std::optional<Acted> Desktop::acted(std::uint64_t number) {
    const State::Holding held{*state_};
    const auto it = std::ranges::find(state_->acted, number, &Acted::number);
    if (it == state_->acted.end()) return std::nullopt;
    auto out = std::move(*it);
    state_->acted.erase(it);
    return out;
}
WindowId Desktop::window_at(double x, double y) const {
    auto& state = *state_;
    const State::Holding held{state};
    const auto [p, s] = state.beneath({x, y});
    const auto* const window = s ? State::root(*p, s->display) : nullptr;
    return window ? window->window : 0;
}

Desktop::Picture Desktop::picture(std::optional<layout::Rect> of, WindowId window) {
    const State::Holding held{*state_};
    const auto* const seen = window ? state_->window(window).second : nullptr;
    const auto* const most = of ? state_->screen_of(*of) : nullptr;
    const auto&       on = seen && seen->on ? *seen->on : most ? *most : state_->first();
    const auto whole = on.whole();
    // One window alone is whole, wherever its edges are; of a screen, what is upon it.
    const auto part = !of ? whole : window ? on.upon(*of) : meet(on.upon(*of), whole);
    if (none(part) || std::int64_t{part.width} * part.height > (1 << 27)) return {};
    // Drawn as a frame is, the part alone kept.
    auto pieces = state_->pieces(on, window);
    for (auto& piece : pieces) piece.at.x -= part.x, piece.at.y -= part.y;
    Picture out{.pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(part.width) * static_cast<std::size_t>(part.height)), .width = part.width, .height = part.height};
    picture::draw(pieces, out.pixels.data(), part.width, {0, 0, part.width, part.height});
    return out;
}

}  // namespace odesk
