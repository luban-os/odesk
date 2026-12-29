// odesk.core: a desktop without a face. Several programs show their windows upon one plane; each is served by osal's rules
// (osal.server), to which this is one more `Stage`: the answer to "where does this window lie". What the plane does is
// xdesk.layout's. Here is what is between the two: who is typed to and pointed at, what each program is told, the plain picture,
// and the facts of it all, which are whole without a picture.
//
//     auto desktop = odesk::Desktop::upon(osal::provided(), {.title = "odesk"});
//     (*desktop)->admit(connection, {.name = "notes", .actor = "agent:dev"});
//     while ((*desktop)->turn(std::chrono::seconds{1})) {}
//
// Every call may come from any thread.
export module odesk.core;

import std;
export import osal.server;
export import xdesk.layout;

export namespace odesk {

namespace layout = xdesk::layout;
using WindowId = layout::Id;

// Who a program is, as whoever started it says; nothing here is a program's own word.
struct Run {
    std::string name;                                 // of the program or of its run
    std::string actor;                                // on whose behalf, as openas writes one; empty: the person at the desktop
    std::string confined;                             // the name of where it runs, for one that is held to opensal §5.3
    std::string position;                                 // what that one is to this desktop ("admin"), where whoever starts it says
    // It is the desktop's own interface: of its windows the one titled `ground` lies beneath every program's, and the one
    // titled `over` above them, both as large as the screen; where they are clear, what lies beneath is seen and pointed at.
    bool        shell { false };
};

// What there is, as anybody may ask it: a person's picture is drawn from the same.
struct Facts {
    // One that a program draws upon: the window itself, a dialog of it, a menu, a list, a tip.
    struct Surface {
        std::uint32_t surface { 0 };                  // by the program's own number
        std::string   as, title;
        layout::Rect  at;                             // upon the screen, without a title
        bool          typed_to { false };
    };
    struct Window {
        WindowId      id { 0 };
        std::uint64_t run { 0 };                      // the number `admit` answered
        std::string   title;
        int           workspace { 0 };                // 0: free on the plane
        std::uint32_t screen { 0 };                   // that has the most of it, while it is shown
        layout::Rect  at;                             // among the screens, its title with it, in logical pixels
        std::uint32_t width { 0 }, height { 0 };      // of what the program draws, logical
        bool          shown { false }, focused { false }, floating { false }, maximized { false }, fullscreen { false }, put_away { false };
        bool          held { false };                 // in a person's hand: it goes with it
        std::uint64_t frames { 0 };                   // that a person could see
        std::vector<Surface> surfaces;                // the window's own first
    };
    struct Workspace {
        int          id { 0 };
        std::string  name, rule;
        layout::Rect at;                              // upon the screen
        std::size_t  windows { 0 };
        bool         current { false };
        std::uint32_t screen { 0 };                   // that shows it, in the workspace view
    };
    // One of the screens. Places are in logical pixels from the top left of the first, which has the desktop's interface; the
    // others lie beside it, and each has its own density and pace.
    struct Screen {
        std::uint32_t number { 0 };
        std::string   id, name;                       // by which it is known again when it comes back; and for a person
        layout::Rect  at;
        double        density { 1 }, refresh { 0 };   // device pixels for a logical one; pictures a second
        int           workspace { 0 };                // the one it shows, in the workspace view
    };
    struct Program {
        std::uint64_t run { 0 };
        std::string   name, actor, confined;
        std::string   speaks;                         // by which protocol what it means is read (opensal §13); empty: it does not say
    };
    // Where programs come in (`listen`): whoever does is who that place says.
    struct Place {
        std::string path;
        Run         run;
    };
    // What an agent asks the person to look at: a window, a rectangle of the screen, or the whole.
    struct LookAt {
        std::uint64_t               number { 0 };
        std::string                 who, why;
        WindowId                    window { 0 };             // 0: of no window
        std::optional<layout::Rect> at;                       // of the window's place, or of the screen where it is of none
        bool                        stays { false };          // until somebody has dealt with it; others go by themselves
        bool operator==(const LookAt&) const = default;
    };
    // One beside the person who has a pointer and a keyboard of their own here (`Desktop::act`).
    struct Participant {
        std::string   who;                            // as openas writes one
        double        x { 0 }, y { 0 };               // their pointer, upon the screen
        WindowId      window { 0 };                   // it is upon; 0: none
        std::string   does;                           // now: "point", "press", "drag", "scroll", "key", "text"; empty: nothing
        std::uint64_t acts { 0 };                     // steps they have done
        bool operator==(const Participant&) const = default;
    };
    std::uint64_t          version { 0 };             // another whenever anything here is
    std::string            view;                      // "workspace" or "wuxian"
    layout::Camera         camera;
    layout::Size           screen;                    // the first, logical pixels
    std::vector<Screen>    screens;
    layout::Rect           trusted;                   // what the desktop keeps of it for what it says itself: nobody else draws there
    bool                   dark { false };            // how the person has it: light letters upon dark
    bool                   stopped { false };         // the agents are, by the person
    std::size_t            waiting { 0 };             // questions that wait for them
    std::uint64_t          log { 0 };                 // the last that was put on record (`Desktop::logged`)
    std::uint64_t          remarks { 0 };             // another whenever somebody remarked something, or a remark was settled
    std::vector<LookAt>    look_at;
    std::vector<Participant> participants;
    std::vector<Workspace> workspaces;
    std::vector<Window>    windows;
    std::vector<Program>   programs;
    std::vector<Place>     places;
};

// A picture of the text, as wide as it needs and `height` pixels high, or none: what draws the names of windows.
struct Written {
    std::vector<std::uint32_t> pixels;                // blue, green, red, opacity, multiplied
    std::int32_t               width { 0 }, height { 0 };
};
using Writes = std::function<Written(std::string_view text, std::int32_t height, std::uint32_t colour)>;

// Where a window is drawn at this moment, on its way to where it is: what the interface says with each of its frames while
// something moves. A person points at what they see; the facts are where it will be.
struct Presented {
    WindowId     window { 0 };
    layout::Rect at;                                  // upon the screen, its title with it
    double       opacity { 1 };
};
// The colours of what the core draws by itself.
struct Style {
    std::uint32_t ground { 0xff16181d }, space { 0xff1f232b }, title { 0xff2a2f3a }, title_focused { 0xff3d5a8c }, ink { 0xffa3aab8 }, ink_focused { 0xffe6e9ef }, edge { 0xff4a5160 }, close { 0xffa3aab8 };
};

// What the desktop says to its person itself, over everything and out of everybody else's reach (odesk.trusted): the
// questions of who waits for an answer, and whether agents work here, whom a person can stop.
struct Question {
    std::uint64_t number { 0 };                       // whoever put it has it by this
    std::string   who, what, why;                     // who asks, what for, and why it is asked about
    std::vector<std::string> choices;                 // what a person can answer; none: no, and yes
    bool operator==(const Question&) const = default;
};
struct Trusted {
    std::vector<Question> questions;                  // the first is the one that is shown
    std::uint32_t         agents { 0 };               // that work here
    std::string           note;                       // a short word beside the strip's own: who read what the person points at
    bool                  stopped { false };
    bool operator==(const Trusted&) const = default;
};
// What a person said to it with their own hand.
struct Said {
    enum class What : std::uint8_t { answer, stop, go_on } what { What::answer };
    std::uint64_t question { 0 };
    std::size_t   choice { 0 };                       // of its choices; of no and yes, 1 is yes
    bool operator==(const Said&) const = default;
};
// What an agent does as by a hand: with a pointer and a keyboard of its own, in one window. Several do at once, each in
// their own window, and none of them moves the person's pointer or writes where the person does. One is carried out whole,
// at the pace of a hand; upon the same program, one after another. The person is waited for and never waits: what they are
// at work in is not touched, and what is done there ends where they come to it.
struct Act {
    struct Point { double x { 0 }, y { 0 }; };        // logical pixels of what the window draws, or of the screen
    struct Press { std::uint32_t button { 0 }; int times { 1 }; };
    struct Drag  { double x { 0 }, y { 0 }; std::uint32_t button { 0 }; };    // held from where the pointer is to there
    struct Scroll { double right { 0 }, down { 0 }; };    // by the steps of a wheel
    struct Key   { std::uint32_t symbol { 0 }, modifiers { 0 }; };            // struck with these held
    struct Text  { std::string text; };               // where the program wants text
    using Step = std::variant<Point, Press, Drag, Scroll, Key, Text>;
    std::string       who;                            // as openas writes one
    WindowId          window { 0 };                   // 0: the one that is seen where the first step points
    std::vector<Step> steps;
};
// How far one came. Not whole: why; `person`, where it is for the person at the desktop, and in how long to ask again.
struct Acted {
    std::uint64_t        number { 0 };
    std::size_t          steps { 0 };                 // that were done
    std::string          why;                         // empty: all were
    bool                 person { false };
    std::chrono::duration<double> again { 0 };
    WindowId             window { 0 };
};
// Its words, in the language of the person.
struct Phrases {
    std::string stops { "Stop agents" }, goes_on { "Let agents go on" };
    std::string asks { "{} asks" };                   // `{}`: who
    std::string yes { "Allow once" }, no { "Refuse" };
};

class Desktop {
public:
    struct Options {
        std::string     title { "odesk" };            // where it is itself a window
        std::uint32_t   width { 1280 }, height { 800 };
        std::uint32_t   screens { 1 };                // windows, each a screen of it
        std::map<std::string, layout::Point> screens_at;    // where the person put them, by their id, and which is the first
        std::string     first_screen;
        layout::Options layout;
        Writes          writes;                       // none: small Latin letters
        Style           style;
        Phrases         phrases;
        std::chrono::nanoseconds pace { 16'000'000 }; // between two moments of an agent's hand (`act`)
    };
    // Upon a display that is asked for, where the system beneath has windows, and otherwise upon the first it has to be taken.
    static std::expected<std::unique_ptr<Desktop>, std::string> upon(const osal::Raise& display, Options options);
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    // A program at the other end is served until one of the two is gone. Its number, never given again.
    std::uint64_t admit(std::shared_ptr<osal::link::End> program, Run run);
    // Programs that connect at this path are admitted, each as `run` says: a program started with `OPENSAL=local:<path>` does.
    // Who may reach the path is the file system's to say; a place for each on whose behalf something runs.
    std::expected<void, std::string> listen(const std::filesystem::path& path, Run run);
    bool listens_no_more(const std::filesystem::path& path);    // those it admitted stay
    // Its windows go, and it is told that nothing serves it.
    bool dismiss(std::uint64_t run);
    // One who reads what a program means is brought to it: their end of a conversation with it by the protocol it speaks. It is
    // told who they are and the most they may do there; what is said passes by nobody else.
    std::expected<std::shared_ptr<osal::link::End>, std::string> read(std::uint64_t run, std::string who, opensal::surface::May most);
    // The program that draws the desktop's interface (`Run::shell`), to be read like any other; none: there is none now.
    std::optional<std::uint64_t> interface() const;

    // What has come is taken, and what is other is drawn; waits for it, at most so long. False when its display is gone or a
    // person closed it.
    bool turn(std::chrono::nanoseconds most);
    // Whoever waits in `turn` is let go.
    void wake();

    // What the person is asked to look at now, all of it: those of a window that is gone are gone with it. Shown by whoever
    // draws the interface.
    void look_at(std::vector<Facts::LookAt> all);

    Facts         facts() const;
    std::uint64_t version() const;

    // What there is to be seen now upon the first screen, or in a part of one (logical pixels): blue, green, red, opacity, device
    // pixels.
    struct Picture {
        std::vector<std::uint32_t> pixels;
        std::int32_t               width { 0 }, height { 0 };
    };
    // `window`: of this one alone, and what lies upon it; nothing of others that are before it, and all of it where a screen ends.
    Picture picture(std::optional<layout::Rect> of = std::nullopt, WindowId window = 0);

    // What can be asked of it; false where there is no such window, or it would change nothing.
    bool focus(WindowId window);
    bool close(WindowId window);                      // the program is asked; it may stay
    bool put_away(WindowId window, bool away);
    bool move_to(WindowId window, int workspace);     // 0: onto the plane
    bool place(WindowId window, const layout::Rect& at);    // its title with it; false for one that a workspace arranges
    bool maximize(WindowId window, bool on);
    bool fullscreen(WindowId window, bool on);
    // Made, where there is none of this number. `screen`: on which, the first where none is said; what that showed before goes
    // to the one that had it.
    bool show(int workspace, std::uint32_t screen = 0);
    // Where a screen lies among the others, its top left; so that they touch and none lies over another it may go a little
    // further. Or it is the first from now on, which has the desktop's interface.
    bool put_screen(std::uint32_t screen, std::optional<layout::Point> at, bool first = false);
    bool step_back(bool wuxian);                      // the whole plane, or one workspace
    bool show_all();                                  // the whole plane, as far off as everything upon it needs
    bool look(const layout::Camera& camera);
    bool rename(int workspace, std::string name);
    bool dark(bool on);                               // what draws the interface goes by it; the core's own words do at once
    bool rule(int workspace, layout::Rule rule);

    // By its interface (`Run::shell`), while it is there: where windows are drawn now, all that are not where the facts of
    // `version` say; the others are there. From the first time on, a window that an operation puts elsewhere waits where it
    // was until this is said of the facts that have it there, and a sixteenth of a second at the most: so the way there is
    // the interface's to draw, and one that is slow or gone holds up nothing. What a hand holds goes with it at once.
    void present(std::uint64_t version, std::span<const Presented> windows);
    // Whether it is typed to: what it shows a person writes in; no longer, who was typed to is again. Super and the space
    // bar say so too, and it is given that stroke.
    void type_to_interface(bool on);
    // What of the screen the interface keeps for itself: no window is arranged there, but one that fills it all.
    void room(const layout::Insets& kept);
    void style(const Style& style);
    Style style() const;
    // How the interface has the person's pointer drawn, by its name, upon screens where `scale` device pixels are a logical one.
    // A name it gives none for is the provider's own, and what a program drew stays as that drew it.
    struct PointerPicture {
        std::string                name;
        std::uint32_t              width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 };    // device pixels
        std::vector<std::uint32_t> pixels;                                                // 0xOORRGGBB, multiplied by the opacity
    };
    // `whole`: there are no others any more. `moves`: it draws the way from one to another, whose first picture is waited for a
    // sixtieth of a second at the most. False, and nothing is other: one is of no such size.
    bool pointers(double scale, std::vector<PointerPicture> pictures, bool whole, bool moves = false);
    // The person's pointer now, for who draws it: of another `version` once it is other, and of another `moved` once it is
    // elsewhere too.
    struct PointerNow {
        std::uint64_t version { 0 }, moved { 0 };
        std::string   name;                           // none: there is no pointer, or one its program drew
        bool          pressed { false };
        bool          sought { false };               // it is shaken: its person looks for it
        std::uint32_t screen { 0 };
        double        scale { 1 };                    // of that screen
        layout::Point at;                             // among the screens, logical pixels
    };
    PointerNow pointer() const;

    // What stands over everything. A press upon it counts where a person's own device made it and moved the pointer there,
    // and half a second after a question came: nobody answers one by a press that was meant for something else.
    void              trusted(Trusted says);
    std::vector<Said> said();                         // since it was last asked; `turn` ends when there is something
    // Something was put on record, whose number this is: whoever waits for what is other is told.
    void              logged(std::uint64_t last, std::uint64_t remarks = 0);
    // What the person points at, where their own hand put the pointer last, and is typed to.
    struct Pointed {
        WindowId      window { 0 }, typed_to { 0 };
        std::uint32_t surface { 0 };                  // by its program's number
        double        x { 0 }, y { 0 };               // in it, logical pixels; of the screen where it is no window
    };
    Pointed           pointed() const;

    // Carried out as `turn` is called; its number. What came of one, said once, when it is over: `turn` ends when one is.
    // Who did nothing for five minutes has no pointer here any more, and nobody but the person while they have them stopped.
    std::uint64_t        act(Act does);
    std::optional<Acted> acted(std::uint64_t number);
    // The window that is seen there, by the screen's logical pixels; 0: none is.
    WindowId             window_at(double x, double y) const;

    // A person's hand upon it, by a program: a check, or one that uses the desktop as a person does. Logical pixels.
    void points(double x, double y);
    void presses(std::uint32_t button, bool down);
    void strikes(std::uint32_t code, bool down);
    void writes(std::string_view text);               // where who is typed to wants text

private:
    struct State;
    explicit Desktop(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

}  // namespace odesk
