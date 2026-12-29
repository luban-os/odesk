module odesk.core;

import std;
import odesk.participant;
import odesk.picture;
import odesk.trusted;
import openhal.link.talk;
import opensal.keys;
import opensal.surface;
import osal.letters;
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

using Message = openhal::display::Message;

// Where a pointer is, or a keyboard goes to: a surface of a program.
struct Upon {
    std::uint64_t program { 0 };
    std::uint32_t display { 0 };
    bool operator==(const Upon&) const = default;
    explicit operator bool() const { return program != 0; }
};
struct Participant;

// A surface of a program: a window of the plane, or what lies beside or upon one.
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
    Rect          around, at;                                              // with its title; what it draws: device pixels of the screen
    layout::Rect  place;                                                   // of a window, by the facts: where it is on its way to
    double        opacity { 1 };
    bool          seen { false }, shown { false };                         // drawn now; by the facts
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
    Pointer                       cursor { .name = "default" };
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
    double              x { 0 }, y { 0 };
    Sides               sides {};
    layout::Rect        from {};                                           // where it was
    std::optional<layout::DragSession> session;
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
    std::int32_t            x { 0 }, y { 0 }, held_x { 0 }, held_y { 0 };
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
std::int32_t pixel_of(std::int32_t value, std::int32_t of) { return static_cast<std::int32_t>((std::int64_t{value} * (of - 1) + input::kAxisMost / 2) / input::kAxisMost); }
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
    std::uint32_t                screen { 0 }, density { kDensity };
    std::int32_t                 width { 0 }, height { 0 };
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
    struct Own { std::uint32_t number { 0 }; std::shared_ptr<link::Shared> memory; std::int32_t width { 0 }; std::vector<Rect> stale; };
    struct Flight { std::uint64_t number { 0 }; std::vector<std::tuple<std::uint64_t, std::uint32_t, std::uint64_t>> of; };
    std::array<Own, 2>                      two;
    std::size_t                             draws { 0 };
    std::optional<Flight>                   flight;
    picture::Together                       together;
    std::uint64_t                           frames { 0 };
    std::uint32_t                           owned { 0 };
    bool                                    dirty { false };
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
        for (auto& [who, one] : others) does_with(*one);
    }
    bool persons(const Participant* by) const { return !by || by == &person; }

    // ── sizes ────────────────────────────────────────────────────────

    double       scale() const { return density / 120.0; }
    std::int32_t pixels(double logical) const { return static_cast<std::int32_t>(std::lround(logical * scale())); }
    Rect         whole() const { return {0, 0, width, height}; }
    layout::Size size() const { return {width / scale(), height / scale()}; }
    Rect         upon_screen(const layout::Rect& r) const {
        const auto left = pixels(r.x), top = pixels(r.y);
        return {left, top, pixels(r.x + r.width) - left, pixels(r.y + r.height) - top};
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
        Shape s{.display = o.display, .of = o.of, .as = o.as, .framed = o.framed, .title = o.title, .logical_width = o.width, .logical_height = o.height};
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
            plane.add(s.window, {o.width / 1.0, o.height + title}, false, {.app_id = p.run.name, .title = o.title});
            if (before && !comes_before(p, s)) plane.focus(*before);
        }
        const bool before = comes_before(p, s);
        p.shapes.push_back(std::move(s));
        lay();
        if (o.as != As::list && o.as != As::tip) {
            if (!persons(p.used)) type_to(*p.used, {p.number, o.display});
            if (before) type_to(person, {p.number, o.display});
        }
        looks_beneath(person);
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
        damage(s->around);
        if (s->window) {
            if (person.hand && person.hand->window == s->window) person.hand.reset();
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
        looks_beneath(person);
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
        if (other || s->at.width != wide || s->at.height != high) return damage(s->at);
        for (auto r : changed) r.x += s->at.x, r.y += s->at.y, damage(meet(r, s->at));
    }

    void take(Program& p, const Set& set, Handles) {
        auto* const s = shape(p, set.display);
        if (!s) return;
        if (s->title != set.title) s->title = set.title, ++version, damage(s->around);
        if (s->window) {
            if (((set.flags & dis::whole_screen) != 0) != plane.fullscreen(s->window)) plane.set_fullscreen(s->window, (set.flags & dis::whole_screen) != 0);
            if (((set.flags & dis::maximised) != 0) != plane.maximized(s->window)) plane.toggle_maximized(s->window);
            away(*s, (set.flags & dis::put_away) != 0);
            if (set.flags & dis::before_others && comes_before(p, *s)) type_to(person, {p.number, s->display});
            if (set.width && set.height && resizes(s->window))
                plane.place(s->window, {s->around.x / scale(), s->around.y / scale(), set.width / scale(), set.height / scale() + (s->framed ? options.layout.title : 0)});
        } else if (set.width && set.height)
            s->logical_width = static_cast<std::uint32_t>(set.width / scale()), s->logical_height = static_cast<std::uint32_t>(set.height / scale());
        lay();
        looks_beneath(person);
    }
    void away(Shape& s, bool put_away) {
        if (((s.flags & dis::put_away) != 0) == put_away) return;
        s.flags ^= dis::put_away;
        damage(s.around);
        ++version;
        if (put_away && person.typed_to.display == s.display) person.typed_to = {}, follow_focus(s.window);
    }

    void take(Program& p, const Pointer& pointer, Handles) {
        if (auto* const s = shape(p, pointer.display)) s->cursor = pointer, shows_pointer();
    }
    void take(Program& p, const Hold& hold, Handles) {
        if (auto* const s = shape(p, hold.display)) s->holds = hold.pointer, shows_pointer();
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
        const auto [p, s] = beneath(static_cast<std::int32_t>(offer.x), static_cast<std::int32_t>(offer.y));
        const Upon to = s ? Upon{p->number, s->display} : Upon{};
        if (auto* const before = program(brought.program); before && !(brought == to)) tell(*before, Offer{.place = offer.place, .number = offer.number, .display = brought.display});
        brought = to, brings = offer.number;
        if (!s) return;
        auto here = offer;
        here.display = s->display, here.x -= static_cast<std::uint32_t>(s->at.x), here.y -= static_cast<std::uint32_t>(s->at.y);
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
        if (width == 0) return;
        const auto placed = plane.arrange(size(), kept);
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
                if (std::exchange(s.opacity, moves ? now->opacity : 1.0) != s.opacity) damage(s.around);
                const bool there = moves ? now->opacity > 0 : s.shown;
                const auto around = moves ? upon_screen(now->at) : it == placed.end() ? s.around : upon_screen(it->rect);
                auto       at = around;
                if (it != placed.end()) {
                    const bool   titled = s.framed && !it->fullscreen;
                    const double title = titled ? options.layout.title * it->zoom * (moves && it->rect.width > 0 ? now->at.width / it->rect.width : 1.0) : 0;
                    const auto   high = std::min(pixels(title), at.height);
                    at.y += high, at.height -= high;
                    if (it->collapsed) at.height = 0;
                    else {
                        const auto wide = std::max(1.0, std::round(it->rect.width / it->zoom * scale()));
                        const auto tall = std::max(1.0, std::round((it->rect.height / it->zoom - (titled ? options.layout.title : 0)) * scale()));
                        s.logical_width = static_cast<std::uint32_t>(std::lround(wide / scale())), s.logical_height = static_cast<std::uint32_t>(std::lround(tall / scale()));
                        says(*p, s, static_cast<std::uint32_t>(wide), static_cast<std::uint32_t>(tall));
                    }
                }
                laid(s, around, at, there);
                stands(*p, s, it == placed.end() ? nullptr : &*it);
            }
            // What lies upon a window, in the order it came.
            for (auto& s : p->shapes) {
                if (s.window != 0) continue;
                if (s.layer != Shape::Layer::windows) {
                    says(*p, s, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
                    laid(s, whole(), whole(), true);
                    stands(*p, s, nullptr);
                    continue;
                }
                const auto* const other = shape(*p, s.of);
                if (!other) continue;
                const auto wide = std::max(1, std::min(pixels(s.logical_width), width)), tall = std::max(1, std::min(pixels(s.logical_height), height));
                Rect at{0, 0, wide, tall};
                if (beside(s.as)) at.x = other->at.x + s.x, at.y = other->at.y + s.y;
                else at.x = other->at.x + (other->at.width - wide) / 2, at.y = other->at.y + (other->at.height - tall) / 2;
                at.x = std::max(0, std::min(at.x, width - wide)), at.y = std::max(0, std::min(at.y, height - tall));
                says(*p, s, static_cast<std::uint32_t>(wide), static_cast<std::uint32_t>(tall));
                laid(s, s.framed ? Rect{at.x - 1, at.y - 1, at.width + 2, at.height + 2} : at, at, other->seen);
                stands(*p, s, nullptr);
            }
        }
    }
    const Presented* drawn_at(WindowId window) const {
        if (const auto it = std::ranges::find(waiting, window, [](const Waits& w) { return w.at.window; }); it != waiting.end()) return &it->at;
        const auto it = std::ranges::find(presented, window, &Presented::window);
        return it == presented.end() ? nullptr : &*it;
    }
    // A window put elsewhere waits where it is drawn, for who draws its way there; one that is new, unseen.
    void waits(const Shape& s, const layout::Rect& to) {
        if (!draws_ways || s.place == to || (person.hand && (person.hand->window == s.window || person.hand->window == 0))) return;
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
    void laid(Shape& s, const Rect& around, const Rect& at, bool seen) {
        if (s.around == around && s.at == at && s.seen == seen) return;
        damage(s.around), damage(around);
        s.around = around, s.at = at, s.seen = seen;
        ++version;
    }
    void says(Program& p, Shape& s, std::uint32_t wide, std::uint32_t high) {
        if (s.wide == wide && s.high == high) return;
        s.wide = wide, s.high = high;
        const Mode mode{wide, high, refresh};
        tell(p, Display{.display = s.display, .origin = Origin::hosted, .density = density, .mode = mode.packed(), .modes = {mode.packed()}});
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
        tell(p, openhal::display::State{s.display, s.flags, place(-s.at.x), place(-s.at.y), place(width), place(height)});
        damage(s.around);
        ++version;
    }
    std::uint32_t refresh { 0 };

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
    void on(const Display& d) {
        if (screen != 0 && d.display != screen) return;
        const auto mode = Mode::of(d.mode);
        const bool first = screen == 0;
        screen = d.display, density = d.density, refresh = mode.refresh;
        width = static_cast<std::int32_t>(mode.width), height = static_cast<std::int32_t>(mode.height);
        if (first && !hosted) below->say(Take{d.display, 0});
        if (first) person.x = width / 2, person.y = height / 2;
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes) s.wide = 0;                          // the density may be another: they are told again
        tells_again();
        lay();
        damage(whole());
        shows_pointer();
    }
    void on(const Gone& g) {
        devices.erase(g.number);
        if (g.number == screen) screen = 0, ended = true, flight.reset();
    }
    void on(const Asked&) { ended = true; }
    void on(const Shown& shown) {
        if (!flight || flight->number != shown.number) return;
        for (const auto& [number, display, frame] : std::exchange(flight, std::nullopt)->of)
            if (auto* const p = program(number)) {
                if (auto* const s = shape(*p, display)) ++s->frames;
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
        if (kinds & (input::kind::pointer | input::kind::pen)) pointed(person, events, report.when);
        if (kinds & input::kind::touch) touched(device->second, events, report.when);
    }
    // Where the desktop is itself a window: it is typed to, or it is not, and then nothing upon it is.
    void on(const openhal::display::State& s) {
        if (!hosted || s.display != screen) return;
        if (const bool now_ = (s.flags & dis::typed_to) != 0; std::exchange(awake, now_) != now_) now_ ? follow_focus() : type_to(person, {});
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
        if (!methods || !screen) return;
        const auto* const s = shape(person.typed_to);
        Typing typing{.display = screen};
        if (s && s->typing.wanted) {
            typing = s->typing, typing.display = screen;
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
        if (code >= kDigit1 && code <= kDigit9) return plane.show(code - kDigit1 + 1), arranged(), true;
        switch (code) {
            case kW: plane.set_view(plane.view() == layout::View::workspace ? layout::View::wuxian : layout::View::workspace); break;
            case kF: if (const auto id = plane.focused()) plane.toggle_fullscreen(*id); break;
            case kQ: if (const auto [p, s] = window(plane.focused().value_or(0)); s) tell(*p, Asked{s->display}); return true;
            case kLeft: plane.move_focus(layout::Direction::left); break;
            case kRight: plane.move_focus(layout::Direction::right); break;
            case kUp: plane.move_focus(layout::Direction::up); break;
            case kDown: plane.move_focus(layout::Direction::down); break;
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
        if (const auto workspace = plane.workspace_of(id); workspace && plane.view() == layout::View::workspace && *workspace != plane.current()) plane.show(*workspace);
        plane.focus(id);
        arranged();
    }
    void arranged() { follow_focus(), lay(), damage(whole()), ++version, looks_beneath(person); }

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
        shows_pointer();
        lay();
        damage(whole());
    }
    static void lets_keys_go(Program& p, const Participant& of) {
        for (const auto code : of.held) tell(p, input::Report{kKeyboard, now(), {Event{ev::key, static_cast<std::uint16_t>(code), 0}.packed()}});
    }
    // Somebody uses a program: it pastes what they copied. Where the person comes, an agent goes.
    void uses(Program& p, Participant& by, std::uint64_t keeps = 0) {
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
        auto placed = plane.arrange(size(), kept);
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
    trusted::Panel                        strip, card;
    std::chrono::steady_clock::time_point asked_at;
    bool                                  by_person { false };             // a person's own device moved the pointer last
    std::vector<Said>                     answers;
    std::uint64_t                         logged { 0 }, remarks { 0 };
    std::int32_t                          person_x { 0 }, person_y { 0 };  // where a person's own device put the pointer last
    static Rect rect_of(const trusted::Panel& panel) { return {panel.at.x, panel.at.y, panel.at.width, panel.at.height}; }
    bool                                  dark_ { false };
    Looks looks() const { return {.dark = dark_ ? openhal::display::Known::yes : openhal::display::Known::no}; }
    void tells_again() {
        const trusted::Look look{.dark = dark_, .phrases = options.phrases, .writes = write_, .scale = scale(), .strip = kept.top > 0 ? kept.top : 30};
        const auto was = rect_of(strip);
        for (auto* const panel : {&strip, &card}) damage(rect_of(*panel));
        strip = trusted::strip(own_words, look), card = trusted::card(own_words, look);
        for (auto* const panel : {&strip, &card}) damage(rect_of(*panel));
        if (rect_of(strip) != was) ++version;
    }
    // Its strip is away while a window fills the screen; a question is not.
    std::vector<const trusted::Panel*> panels() const {
        std::vector<const trusted::Panel*> out;
        const auto id = plane.focused();
        if (!strip.pixels.empty() && !(card.pixels.empty() && plane.view() == layout::View::workspace && id && plane.fullscreen(*id))) out.push_back(&strip);
        if (!card.pixels.empty()) out.push_back(&card);
        return out;
    }
    bool trusted_at(std::int32_t at_x, std::int32_t at_y) const {
        return std::ranges::any_of(panels(), [&](const auto* panel) { return panel->at.has(at_x, at_y); });
    }
    void answered(const Participant& by) {
        for (const auto* const panel : panels())
            for (const auto& button : panel->buttons) {
                if (!button.at.has(by.x - panel->at.x, by.y - panel->at.y)) continue;
                if (panel == &card && std::chrono::steady_clock::now() - asked_at < std::chrono::milliseconds{500}) continue;
                answers.push_back(button.means);
                ring(true);
            }
    }

    static bool has(const Rect& r, std::int32_t at_x, std::int32_t at_y) { return at_x >= r.x && at_y >= r.y && at_x < r.x + r.width && at_y < r.y + r.height; }
    // The topmost that takes a pointer there. One that a modal dialog keeps a person from takes none.
    std::pair<Program*, Shape*> beneath(std::int32_t at_x, std::int32_t at_y) {
        if (trusted_at(at_x, at_y)) return {};
        for (const auto& [p, s] : before()) {
            if (s->as == As::tip || !has(s->around, at_x, at_y)) continue;
            // Where the interface's upper layer is clear, there is nothing of it. (Of one that was not drawn yet nothing is read.)
            if (s->layer == Shape::Layer::over) {
                if (s->across != width || s->down != height) continue;
                if (s->pixels.empty()) reads(*s);
                if (s->pixels[static_cast<std::size_t>(at_y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(at_x)] >> 24 < 16) continue;
            }
            const bool kept = std::ranges::any_of(p->shapes, [&](const Shape& other) { return other.as == As::modal && other.of == s->display; });
            if (kept) return {};
            return {p, s};
        }
        return {};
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
        return {{ev::abs, ev::abs_x, axis_of(by.x - s.at.x, s.at.width)}, {ev::abs, ev::abs_y, axis_of(by.y - s.at.y, s.at.height)}};
    }
    // What lies beneath a pointer that did not move may be another.
    void looks_beneath(Participant& by) { moves(by, by.x, by.y, now()); }
    // `by_hand`: it was moved; else what lies beneath it may be another, and only that is told.
    void moves(Participant& by, std::int32_t to_x, std::int32_t to_y, std::uint64_t when, bool by_hand = false) {
        by.pointing = by.pointing || by_hand;
        if (width == 0 || !by.pointing) return;
        by.x = std::clamp(to_x, 0, width - 1), by.y = std::clamp(to_y, 0, height - 1);
        if (by.hand) return carries(by, when);
        Upon to = by.pressed_on;
        if (!to)
            if (const auto [p, s] = beneath(by.x, by.y); s && has(s->at, by.x, by.y) && !p->at_work) to = {p->number, s->display};
        enters(by, to, when);
        tells_place(by, when);
        if (!hosted) below->say(Point{screen, static_cast<std::uint32_t>(by.x), static_cast<std::uint32_t>(by.y)});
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
        if (&by == &person) shows_pointer();
    }
    void tells_place(Participant& by, std::uint64_t when) {
        if (const auto* const s = shape(by.over); s && std::exchange(by.told_at, place_upon(by, *s)) != by.told_at) report(*program(by.over.program), by.told_at, when);
    }
    void pointed(Participant& by, std::span<const Event> events, std::uint64_t when) {
        std::int32_t right = 0, down = 0;
        std::optional<std::int32_t> to_x, to_y;
        std::vector<Event> turns;
        for (const auto& e : events) {
            if (e.type == ev::rel && e.code == ev::rel_x) right += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_y) down += e.value;
            else if (e.type == ev::rel) turns.push_back(e);
            else if (e.type == ev::abs && e.code == ev::abs_x) to_x = pixel_of(e.value, width);
            else if (e.type == ev::abs && e.code == ev::abs_y) to_y = pixel_of(e.value, height);
        }
        const auto* const holder = shape(by.typed_to);
        if (holder && holder->holds) {                                     // it stays where it is, and its motion is told alone
            if (to_x) right += *to_x - std::exchange(by.held_x, *to_x);
            if (to_y) down += *to_y - std::exchange(by.held_y, *to_y);
            if (right || down) report(*program(by.typed_to.program), {{ev::rel, ev::rel_x, right}, {ev::rel, ev::rel_y, down}}, when);
        } else if (to_x || to_y || right || down) {
            by.held_x = to_x.value_or(by.x), by.held_y = to_y.value_or(by.y);
            by_person = true, person_x = to_x.value_or(by.x) + right, person_y = to_y.value_or(by.y) + down;
            moves(by, to_x.value_or(by.x) + right, to_y.value_or(by.y) + down, when, true);
        }
        for (const auto& e : events)
            if (e.type == ev::key && e.code == ev::here && e.value == 0 && !by.hand) leave(by, when);
            else if (e.type == ev::key && ((e.code >= ev::left && e.code <= ev::extra) || e.code == ev::touch)) presses(by, e.code == ev::touch ? ev::left : e.code, e.value != 0, when, by_person);
        if (!turns.empty() && !by.over && plane.view() == layout::View::wuxian) {
            double notches = 0;
            for (const auto& e : turns)
                if (e.code == ev::rel_wheel_hi) notches += e.value / 120.0;
            plane.zoom_at(std::pow(1.1, notches), by.x / scale(), by.y / scale());
            arranged();
        } else if (!turns.empty() && by.over) report(*program(by.over.program), std::move(turns), when);
    }
    // A finger is told of upon the surface it came down on; one that came down upon what is the desktop's is a hand of its own.
    Upon                        fingers_on;
    std::set<std::int32_t>      fingers;
    std::int32_t                slot { 0 };
    std::optional<std::int32_t> finger;                                    // the slot of that one
    std::pair<std::int32_t, std::int32_t> pointer_was;                     // which the pointer does not go with
    // What that one does; the others do nothing meanwhile. `of`: the slot these begin with.
    void carried_by(std::span<const Event> events, std::int32_t of, std::uint64_t when) {
        bool moved = false, gone = false;
        for (const auto& e : events) {
            if (e.type != ev::abs) continue;
            if (e.code == ev::abs_slot) of = e.value;
            else if (of != *finger) continue;
            else if (e.code == ev::abs_tracking) gone = e.value < 0;
            else if (e.code == ev::abs_touch_x) person.x = pixel_of(e.value, width), moved = true;
            else if (e.code == ev::abs_touch_y) person.y = pixel_of(e.value, height), moved = true;
        }
        if (moved && person.hand) carries(person, when);
        if (!gone) return;
        if (person.hand) lets_go(person, when);
        std::tie(person.x, person.y) = pointer_was, finger.reset();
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
            const auto at_x = pixel_of(*to_x, width), at_y = pixel_of(*to_y, height);
            if (trusted_at(at_x, at_y)) {
                person.x = person_x = at_x, person.y = person_y = at_y, by_person = true;
                return answered(person);
            }
            auto [p, s] = beneath(at_x, at_y);
            if (p) uses(*p, person, kPresses);
            s = dismiss(person, p, s);
            if (s) pressed_upon(person, *p, *s);
            // Upon what is the desktop's, a finger does as the pointer does there.
            const auto was = std::pair{std::exchange(person.x, at_x), std::exchange(person.y, at_y)};
            if (!person.hand && (s ? takes(person, *p, *s, s, ev::left) : takes_plane(person))) {
                finger = value(ev::abs_slot).value_or(of), pointer_was = was;
                if (person.hand) person.hand->finger = when, person.hand->last = when;
                return;
            }
            std::tie(person.x, person.y) = was;
            if (!s) return;
            fingers_on = {p->number, s->display};
            tell(*p, input::Capabilities{.device = kFingers, .kinds = input::kind::touch, .display = fingers_on.display, .axes = device.axes});
        }
        const auto* const s = shape(fingers_on);
        input::Report     to{.device = kFingers, .when = when};
        for (auto e : events) {
            const auto upon = [&](std::int32_t all, std::int32_t from, std::int32_t of) { return axis_of(pixel_of(e.value, all) - from, of); };
            if (e.type == ev::abs && e.code == ev::abs_slot) of = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_tracking) e.value >= 0 ? void(fingers.insert(of)) : void(fingers.erase(of));
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_x) e.value = upon(width, s->at.x, s->at.width);
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_y) e.value = upon(height, s->at.y, s->at.height);
            to.events.push_back(e.packed());
        }
        if (s) tell(*program(fingers_on.program), std::move(to));
        if (fingers.empty()) fingers_on = {};
    }

    void presses(Participant& by, std::uint16_t button, bool down, std::uint64_t when, bool own_hand = false) {
        if (down && by.buttons.empty() && trusted_at(by.x, by.y)) {
            if (own_hand && button == ev::left) answered(by);
            return void(by.ignored = button);
        }
        if (!down && std::exchange(by.ignored, by.ignored == button ? 0 : by.ignored) == button) return;
        if (down && by.buttons.empty()) {
            auto [p, s] = beneath(by.x, by.y);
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
        if (!framed || !framed->window || (has(framed->at, by.x, by.y) && !(framed->framed && sides_at(by, *framed).any()))) return false;
        return titled(by, p, *framed, button), true;
    }
    // Or upon the plane itself, which goes with the hand.
    bool takes_plane(Participant& by) {
        if (plane.view() != layout::View::wuxian) return false;
        by.hand = Hand{.x = by.x / scale(), .y = by.y / scale()};
        return true;
    }
    void titled(Participant& by, Program& p, Shape& s, std::uint16_t button) {
        if (button != ev::left) return;
        const auto sides = sides_at(by, s);
        if (!sides.any() && by.y < s.at.y && by.x >= s.around.x + s.around.width - (s.at.y - s.around.y)) return tell(p, Asked{s.display});
        holds(by, s, sides);
    }
    void holds(Participant& by, const Shape& s, Sides sides) {
        by.hand = Hand{.window = s.window, .x = by.x / scale(), .y = by.y / scale(), .sides = sides, .from = logical(s.around)};
    }
    // The sides a person has where they press: of a window that may have any size, within some pixels of its edge.
    Sides sides_at(const Participant& by, const Shape& s) const {
        if (!s.window || !resizes(s.window)) return {};
        const auto reach = pixels(kReach);
        const auto& r = s.around;
        return {.left = by.x < r.x + reach, .top = by.y < r.y + reach / 2, .right = by.x >= r.x + r.width - reach, .bottom = by.y >= r.y + r.height - reach};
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
        if (plane.view() != layout::View::workspace || plane.workspace_of(id) != plane.current() || plane.fullscreen(id) || plane.maximized(id)) return false;
        const auto session = plane.begin_drag(id, s->at.x + s->at.width / 2, s->at.y + s->at.height / 2);
        const auto typed = plane.focused();
        plane.drop(session, plane.drop_at(session, at.x + at.width / 2, at.y + at.height / 2));
        if (typed) plane.focus(*typed);  // a hand that puts one down goes on in it; who asks for a place alone does not
        return true;
    }
    std::optional<std::uint32_t> area_at(const Participant& by, const Shape& s) const {
        std::optional<std::uint32_t> found;
        for (std::size_t i = 0; i + 4 < s.areas.size(); i += 5) {
            const auto at = [&](std::size_t n) { return static_cast<std::int32_t>(s.areas[i + n]); };
            if (has({s.at.x + at(1), s.at.y + at(2), at(3), at(4)}, by.x, by.y)) found = s.areas[i];
        }
        return found;
    }
    void borders(Participant& by, Program& p, Shape& s, std::uint16_t button, std::uint32_t what) {
        namespace area = openhal::display::area;
        if (button != ev::left) return;
        if (what == area::close) return tell(p, Asked{s.display});
        if (what == area::move) return holds(by, s, {});
        if (what == area::maximise) return plane.toggle_maximized(s.window), arranged();
        if (what == area::put_away) return away(s, true), arranged();
        if (!resizes(s.window)) return;
        holds(by, s, {.left = what == area::top_left || what == area::left || what == area::bottom_left, .top = what >= area::top_left && what <= area::top_right,
                  .right = what >= area::top_right && what <= area::bottom_right, .bottom = what >= area::bottom_right && what <= area::bottom_left});
    }
    layout::Rect logical(const Rect& r) const { return {r.x / scale(), r.y / scale(), r.width / scale(), r.height / scale()}; }
    // Whether the windows lie along a strip that is longer than the screen: it goes along with a finger.
    bool goes_along(WindowId id) const {
        const auto workspace = plane.workspace_of(id);
        const auto* const info = workspace ? plane.workspace_info(*workspace) : nullptr;
        if (!info || info->rule != layout::Rule::tile || info->flow != layout::Flow::horizontal) return false;
        if (plane.view() != layout::View::workspace || plane.floating(id) || plane.fullscreen(id)) return false;
        for (const auto& [number, p] : programs)
            for (const auto& s : p->shapes)
                if (s.window && plane.workspace_of(s.window) == workspace && !plane.floating(s.window) && (s.place.x < 0 || s.place.x + s.place.width > size().width)) return true;
        return false;
    }
    void carries(Participant& by, std::uint64_t when) {
        auto&        hand = by.hand;
        const double at_x = by.x / scale(), at_y = by.y / scale();
        // A finger along a title at once: the strip goes with it. One that rested there first has picked the window up.
        if (hand->finger && hand->window && !hand->session && !hand->sides.any() && when - *hand->finger < kRests) {
            const auto along = std::abs(at_x - hand->x), aside = std::abs(at_y - hand->y);
            if (std::hypot(along, aside) < 8) return;
            if (along > aside && goes_along(hand->window)) hand->window = 0;
        }
        if (hand->window == 0) {
            const auto along = at_x - std::exchange(hand->x, at_x);
            if (const auto since = static_cast<double>(when - std::exchange(hand->last, when)) / 1e9; hand->finger && since > 0) hand->speed = hand->speed == 0 ? along / since : std::lerp(along / since, hand->speed, std::exp(-since / 0.04));
            plane.pan(along, at_y - std::exchange(hand->y, at_y));
            return lay(), damage(whole());
        }
        if (const auto& sides = hand->sides; sides.any()) {
            auto to = hand->from;
            const auto right = at_x - hand->x, down = at_y - hand->y;
            if (sides.left) to.width = std::max(kLeast, to.width - right), to.x = hand->from.x + hand->from.width - to.width;
            if (sides.top) to.height = std::max(kLeast, to.height - down), to.y = hand->from.y + hand->from.height - to.height;
            if (sides.right) to.width = std::max(kLeast, to.width + right);
            if (sides.bottom) to.height = std::max(kLeast, to.height + down);
            plane.place(hand->window, to);
            return lay(), damage(whole());
        }
        if (!hand->session && std::hypot(at_x - hand->x, at_y - hand->y) >= 4) hand->session = plane.begin_drag(hand->window, hand->x, hand->y);
        if (hand->session) damage(whole());
    }
    void lets_go(Participant& by, std::uint64_t when) {
        const auto done = *std::exchange(by.hand, std::nullopt);
        if (done.finger && done.window == 0 && plane.view() == layout::View::workspace) return lands(when - done.last < 100'000'000 ? done.speed : 0);
        if (done.session) {
            plane.drop(*done.session, plane.drop_at(*done.session, by.x / scale(), by.y / scale()));
            arranged();
        }
    }
    // A strip that a finger let go of comes to rest with a window at the start of the screen: a neighbour, or the one it was at.
    // That one is typed to, where the one typed to is not seen whole.
    void lands(double speed) {
        const auto most = size().width / 2;
        plane.pan(std::clamp(speed * kGlides, -most, most), 0);
        plane.snap_scroll();
        const auto placed = plane.arrange(size(), kept);
        const auto whole_seen = [&](const layout::Placement& each) { return each.tiled && each.rect.x >= -0.5 && each.rect.x + each.rect.width <= size().width + 0.5; };
        const auto on = std::ranges::find(placed, plane.focused().value_or(0), &layout::Placement::id);
        if (on == placed.end() || !whole_seen(*on))
            if (const auto first = std::ranges::find_if(placed, whole_seen); first != placed.end()) plane.focus(first->id);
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
            if (keyboard_layout) one->keyboard.hear(*keyboard_layout);
        }
        return *one;
    }
    // For how long a program is the person's yet: they pressed or wrote in it, or hold something there. Nanoseconds.
    std::uint64_t at_work_for(const Program& p) const {
        const bool holds = (!person.buttons.empty() && person.over.program == p.number) || (!person.held.empty() && person.typed_to.program == p.number) || fingers_on.program == p.number
                           || (person.hand && std::ranges::contains(p.shapes, person.hand->window, &Shape::window));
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
        looks_beneath(person);                                             // it may be theirs again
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
            looks_beneath(person);                                         // the program has one pointer
        }
        while (one.next <= now()) {
            if (one.moments.empty()) {
                if (one.step == one.act.steps.size()) return Ends{};
                const auto& step = one.act.steps[one.step];
                one.moments = participant::moments(step, (by.x - (one.of_screen ? 0 : s->at.x)) / scale(), (by.y - (one.of_screen ? 0 : s->at.y)) / scale(), printed);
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
                const auto* const on = within(p, s, by.x, by.y);
                if (!on) return std::unexpected("nothing that the window draws takes a pointer there: a title and an edge are the desktop's, and a dialog that waits keeps what is behind it");
                to = {p.number, on->display};
            }
            enters(by, to, when), tells_place(by, when);
            return true;
        };
        switch (moment.what) {
        case Moment::What::to:
            by.x = pixels(moment.x) + (one.of_screen ? 0 : s.at.x), by.y = pixels(moment.y) + (one.of_screen ? 0 : s.at.y);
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
                if (const auto* const on = within(p, s, by.x, by.y)) enters(by, {p.number, on->display}, when), tells_place(by, when);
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
    static Shape* within(Program& p, const Shape& of, std::int32_t at_x, std::int32_t at_y) {
        for (auto& s : p.shapes | std::views::reverse) {
            if (s.as == As::tip || root(p, s.display) != &of || !has(s.at, at_x, at_y)) continue;
            const bool kept = std::ranges::any_of(p.shapes, [&](const Shape& other) { return other.as == As::modal && other.of == s.display; });
            return kept ? nullptr : &s;
        }
        return nullptr;
    }

    void shows_pointer() {
        if (!screen) return;
        const auto* const s = shape(person.over);
        const auto* const holder = shape(person.typed_to);
        Pointer shows{.display = screen};
        if (holder && holder->holds) {}                                    // none
        else shows.name = s && !s->cursor.name.empty() ? s->cursor.name : "default";
        below->say(shows);
    }

    // ── the plain picture ────────────────────────────────────────────

    void damage(const Rect& of) {
        const auto r = meet(of, whole());
        if (none(r)) return;
        for (auto& own : two) {
            picture::add(own.stale, r);
            if (own.stale.size() > 64) own.stale = {whole()};
        }
        dirty = true;
    }
    Writes write_ = [this](std::string_view text, std::int32_t high, std::uint32_t colour) { return writes(std::string(text), high, colour); };
    const Written& writes(const std::string& text, std::int32_t high, std::uint32_t colour) {
        if (written.size() > 256) written.clear();
        auto& known = written[{text, high, colour}];
        if (known.height == 0) known = options.writes ? options.writes(text, high, colour) : small_letters(text, high, colour);
        return known;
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
    std::vector<picture::Piece> pieces(WindowId alone = 0) {
        std::vector<picture::Piece> all{{.at = whole(), .colour = plane.view() == layout::View::wuxian ? options.style.ground : options.style.space}};
        if (plane.view() == layout::View::wuxian)
            for (const auto& frame : plane.frames()) all.push_back({.at = upon_screen(frame.screen), .colour = options.style.space});
        for (const auto& [p, s] : before() | std::views::reverse)
            if (const auto* const of = alone ? root(*p, s->display) : nullptr; !alone || (of && of->window == alone)) shows(all, *p, *s);
        if (alone) return all;
        if (const auto& hand = person.hand; hand && hand->session) {
            const auto preview = plane.preview(*hand->session, plane.drop_at(*hand->session, person.x / scale(), person.y / scale()));
            for (const auto& r : {preview.box, preview.half, preview.target, preview.line})
                if (r) all.push_back({.at = upon_screen(*r), .colour = kDrop, .opaque = false});
        }
        for (const auto* const panel : panels())
            all.push_back({.at = rect_of(*panel), .pixels = picture::Pixels{panel->pixels.data(), static_cast<std::uint32_t>(panel->at.width), panel->at.width, panel->at.height}, .opaque = false});
        return all;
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
    void compose() {
        if (!dirty || flight || !screen || width == 0) return;
        dirty = false;
        Flight next{.number = ++frames, .of = {}};
        for (auto& [number, p] : programs)
            for (auto& s : p->shapes)
                if (s.waits && s.seen) next.of.emplace_back(number, s.display, *std::exchange(s.waits, std::nullopt));
        auto&      into = two[draws];
        const auto stride = static_cast<std::uint32_t>(width) * 4;
        const auto bytes = std::uint64_t{stride} * static_cast<std::uint32_t>(height);
        if (!into.memory || into.memory->bytes().size() < bytes || into.width != width) {
            if (into.memory) below->say(provider::Forget{into.number});
            const auto unit = std::max(below->memory_unit(), link::Shared::unit());
            auto       memory = link::Shared::make((bytes + unit - 1) / unit * unit);
            if (!memory) return;
            into = {.number = ++owned, .memory = *std::move(memory), .width = width, .stale = {whole()}};
            below->say(provider::Memory{into.number, into.memory->bytes().size()}, std::span(&into.memory->file(), 1));
        }
        const auto all = pieces();
        for (const auto& r : into.stale) picture::draw(all, reinterpret_cast<std::uint32_t*>(into.memory->bytes().data()), width, r, &together);
        Frame f{.display = screen, .number = next.number, .memory = into.number, .stride = stride, .width = static_cast<std::uint32_t>(width), .height = static_cast<std::uint32_t>(height)};
        f.changed = packed(into.stale);
        into.stale.clear();
        draws = 1 - draws;
        flight = std::move(next);
        below->say(f);
    }

    std::vector<Facts::Surface> surfaces_of(Program& p, const Shape& window) const {
        constexpr std::array<std::string_view, 6> kNames{"window", "dialog", "modal", "menu", "list", "tip"};
        std::vector<Facts::Surface> all;
        for (const auto& s : p.shapes)
            if (root(p, s.display) == &window)
                all.push_back({.surface = s.display - kAskedFor, .as = std::string(kNames[static_cast<std::size_t>(s.as)]), .title = s.title, .at = logical(s.at), .typed_to = typed_in(p, s)});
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
        if (p->run.shell) of_.presented.clear(), of_.waiting.clear(), of_.draws_ways = of_.interface_typed = false, of_.kept = {}, of_.arranged();                // what it was moving is where it is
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
    state->drops = has(part::drop);
    if (!state->hosted && !has(part::display)) return std::unexpected("the displays' provider has none to be asked for and none to be taken");
    if (state->hosted) {
        const auto& o = state->options;
        state->screen = kAskedFor + 1;
        state->below->say(Open{.display = state->screen, .title = o.title, .width = o.width, .height = o.height});
    }
    auto desktop = std::unique_ptr<Desktop>(new Desktop{std::move(state)});
    // It is there once it has a size.
    for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds{10}; desktop->state_->width == 0;) {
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
        out.participants.push_back({.who = who, .x = one->x / state.scale(), .y = one->y / state.scale(), .window = on ? on->window : 0, .does = std::string(one->does), .acts = one->acts});
    }
    const auto screen = out.screen = state.size();
    if (!state.strip.pixels.empty()) out.trusted = state.logical(State::rect_of(state.strip));
    const auto frames = state.plane.view() == layout::View::wuxian ? state.plane.frames() : std::vector<layout::Frame>{};
    for (const auto id : state.plane.workspaces()) {
        const auto* const info = state.plane.workspace_info(id);
        if (!info) continue;
        const auto frame = std::ranges::find(frames, id, &layout::Frame::id);
        out.workspaces.push_back({.id = id, .name = info->name, .rule = std::string(openwx::name(info->rule)), .at = frame == frames.end() ? layout::Rect{0, 0, screen.width, screen.height} : frame->screen,
                                  .windows = state.plane.windows_in(id).size(), .current = id == state.plane.current()});
    }
    for (const auto& [number, p] : state.programs) {
        if (p->run.shell) continue;                                        // it is no program of a person's
        out.programs.push_back({.run = number, .name = p->run.name, .actor = p->run.actor, .confined = p->run.confined, .speaks = p->readers->speaks().protocol});
        for (const auto& s : p->shapes)
            if (s.window)
                out.windows.push_back({.id = s.window, .run = number, .title = s.title, .workspace = state.plane.workspace_of(s.window).value_or(0), .at = s.place,
                                       .width = s.logical_width, .height = s.logical_height, .shown = s.shown, .focused = state.plane.focused() == s.window,
                                       .floating = state.plane.floating(s.window), .maximized = state.plane.maximized(s.window), .fullscreen = state.plane.fullscreen(s.window),
                                       .put_away = (s.flags & dis::put_away) != 0, .held = state.person.hand && (state.person.hand->window == s.window || state.person.hand->window == 0), .frames = s.frames, .surfaces = state.surfaces_of(*p, s)});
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
    return state_->does(window, [&](Program&, Shape&) {
        if (state_->plane.maximized(window) != on) state_->plane.toggle_maximized(window);
    });
}
bool Desktop::place(WindowId window, const layout::Rect& at) {
    const State::Holding held{*state_};
    if (!state_->window(window).second || at.width < 1 || at.height < 1) return false;
    if (state_->resizes(window)) state_->plane.place(window, at);
    else if (!state_->puts(window, at)) return false;
    state_->arranged();
    state_->ring();
    return true;
}
bool Desktop::fullscreen(WindowId window, bool on) {
    return state_->does(window, [&](Program&, Shape&) { state_->plane.set_fullscreen(window, on); });
}
bool Desktop::show(int workspace) {
    return state_->does([&] { return workspace >= 1 && workspace <= state_->options.layout.max_workspaces && (state_->plane.show(workspace), true); });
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
    state_->moves(state_->person, state_->pixels(x), state_->pixels(y), now(), true);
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
    state_->looks_beneath(state_->person);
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
    const auto [p, s] = state.beneath(state.person_x, state.person_y);
    Pointed out{.typed_to = state.plane.focused().value_or(0)};
    const auto* const window = s ? State::root(*p, s->display) : nullptr;
    const bool upon = window && window->window;
    if (upon) out.window = window->window, out.surface = s->display;
    out.x = (state.person_x - (upon ? s->at.x : 0)) / state.scale(), out.y = (state.person_y - (upon ? s->at.y : 0)) / state.scale();
    return out;
}
void Desktop::style(const Style& style) {
    const State::Holding held{*state_};
    state_->options.style = style, state_->written.clear(), state_->tells_again();
    state_->damage(state_->whole());
    state_->ring();
}

Style Desktop::style() const {
    const std::lock_guard held{state_->mutex};
    return state_->options.style;
}

void Desktop::writes(std::string_view text) {
    const State::Holding held{*state_};
    state_->on(Text{state_->screen, true, std::string(text), 0, 0});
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
        in = state.beneath(state.pixels(first->x), state.pixels(first->y));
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
    const auto [p, s] = state.beneath(state.pixels(x), state.pixels(y));
    const auto* const window = s ? State::root(*p, s->display) : nullptr;
    return window ? window->window : 0;
}

Desktop::Picture Desktop::picture(std::optional<layout::Rect> of, WindowId window) {
    const State::Holding held{*state_};
    const auto whole = state_->whole();
    const auto part = of ? meet(state_->upon_screen(*of), whole) : whole;
    if (none(part)) return {};
    // Drawn as a frame is, the part alone kept.
    auto pieces = state_->pieces(window);
    for (auto& piece : pieces) piece.at.x -= part.x, piece.at.y -= part.y;
    Picture out{.pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(part.width) * static_cast<std::size_t>(part.height)), .width = part.width, .height = part.height};
    picture::draw(pieces, out.pixels.data(), part.width, {0, 0, part.width, part.height});
    return out;
}

}  // namespace odesk
