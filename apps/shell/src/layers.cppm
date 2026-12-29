// odesk.shell:layers — the two layers and what stands on them. A place (`bar`, `ground`, `find`, `views`, `notices`; the
// person's pointer itself, `pointer` (:pointer), and what goes with it over everything, `pointer_effects`) shows
// the views of the plugins that contribute to it. A view is given the facts of the desktop and does the desktop's
// operations; it is given nothing else, so whatever a person sees on it an agent can ask.
//
//   given     state        everything, as `desktop.state` gives it
//             time         {hours, minutes, text}
//             open         the name of the view that is open ("" none)
//             room         {start, end}: what is taken at the bar's ends
//             pointer      {name, pressed, sought, x, y}: the person's (x and y for `pointer_effects` alone)
//             then         a moment that was, while `interface.moment` looks at one: {index, count, text, words, name, plays}
//   lists     windows, workspaces, programs; agents, those a place is kept for, each with what it did last; log, what was
//             done, the latest first; past, the windows as they were at that moment, their places in hundredths of the
//             screen; notices, what went wrong or what an agent asks the person to look at: {id, text, tone, who, name,
//             participant, window, number}
//   verbs     every operation of the desktop's catalog, by its name; `interface.open` {view}, `interface.close`,
//             `interface.moment` {to}: the first is 0; `interface.play`: from the moment looked at to the last, or stop;
//             `interface.dismiss` {id}: a notice, `interface.go_there` {id}: to the window it is about
export module odesk.shell:layers;

import std;
import omui.view;
import workbench;
import :desk;
import :pointer;
import :ways;

export namespace odesk::shell {

struct Options {
    std::vector<std::filesystem::path> plugins;       // directories of them, each found and enabled
    // This person's own set, changed while the desktop runs (workbench's PluginDesign, the subject `plugin` of the upper
    // layer): it begins as the first of `plugins` is, and follows it where nothing was changed here. Empty: the ones of
    // `plugins` as they are, and none is changed.
    std::filesystem::path              own;
    double                             bar { 36 };    // how high the bar is, logical pixels
    // What time it is, seconds since 1970, and how far this place's is from it; as the system has them.
    std::function<std::int64_t()> clock;
    std::function<std::int64_t(std::int64_t at)> local;
};

// The components a plugin's view may name are known from here on: omui's, and the field that finds (`catalog_palette`).
void know_components();

class Interface {
public:
    // `ground` and `over`: the runtimes of the two layers' windows. The desk is given by `meets` once it is there.
    Interface(omui::Runtime& ground, omui::Runtime& over, Options options);
    ~Interface();
    Interface(const Interface&) = delete;
    Interface& operator=(const Interface&) = delete;

    // The desktop it is of; asked from now on.
    void meets(Desk& desk);
    void told(Facts facts);
    void told(const PointerNow& pointer);
    // What did not work, a line each, as it is found: a plugin's view that does not read, a request that was refused.
    [[nodiscard]] const std::vector<std::string>& troubles() const;
    [[nodiscard]] workbench::PluginHost& plugins();
    // The set as it is designed (none without `Options::own`).
    [[nodiscard]] workbench::PluginDesign* design();

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace odesk::shell
