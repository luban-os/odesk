// odesk.shell:desk — the desktop as its interface has it: a conversation that waits for what is other, and one that asks.
// Each on a thread of its own, so that a desktop that is slow to answer holds up no frame.
export module odesk.shell:desk;

import std;
export import omui.core;

export namespace odesk::shell {

struct Rect {
    double x { 0 }, y { 0 }, width { 0 }, height { 0 };
    bool operator==(const Rect&) const = default;
};
// Of the facts, what the interface itself goes by; `all` is what plugins are given (`desktop.state`).
struct Facts {
    struct Window {
        std::uint64_t id { 0 };
        Rect          at;                             // upon the screen, its title with it
        bool          shown { false }, held { false };    // `held`: a person has it in their hand
        bool operator==(const Window&) const = default;
    };
    std::uint64_t       version { 0 };
    std::vector<Window> windows;
    omui::Value         all;
};
std::optional<Facts> facts_of(omui::Value state);

struct Drawn {
    std::uint64_t window { 0 };
    Rect          at;
    double        opacity { 1 };
};

struct Answer {
    bool        done { false };
    omui::Value data;
    std::string error;                                // what is wrong, in words
};

// The person's pointer (interface.pointer).
struct PointerNow {
    std::string   name;                               // opensal's; none: there is no pointer, or one its program drew
    bool          pressed { false }, sought { false };
    double        scale { 1 };                        // of the screen it is upon
    double        x { 0 }, y { 0 };                   // among the screens, logical pixels
    bool operator==(const PointerNow&) const = default;
};
PointerNow pointer_of(const omui::Value& answer);

// What the interface asks and is told; the desktop that runs, or a stand-in of a test.
class Desk {
public:
    virtual ~Desk() = default;
    // A request of the desktop's catalog, as a line. `then` is called where the interface runs.
    virtual void ask(std::string line, std::function<void(const Answer&)> then = {}) = 0;
    // Where windows are drawn now (interface.present): of several said before one is taken, the last.
    virtual void present(std::uint64_t version, std::vector<Drawn> windows) = 0;
    // From now on what the pointer is is told (Home::pointer), and where, if `places`; of several before a frame, the last.
    virtual void follow_pointer(bool places) = 0;
};

// Where the interface runs: `run` calls what it is given there, soon, from any thread.
struct Home {
    std::function<void(std::function<void()>)> run;
    std::function<void(Facts)>                 told;  // everything, whenever anything is other
    std::function<void(PointerNow)>            pointer;
    std::function<void(std::string)>           gone;  // nothing serves it any more
};
// The desktop at this endpoint (`odesk.interface`).
std::expected<std::unique_ptr<Desk>, std::string> desk_at(std::string endpoint, Home home);

}  // namespace odesk::shell
