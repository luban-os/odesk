// odesk.shell:layers — the two layers and what stands on them. A place (`bar`, `ground`, `find`, `views`, `notices`) shows
// the views of the plugins that contribute to it. A view is given the facts of the desktop and does the desktop's
// operations; it is given nothing else, so whatever a person sees on it an agent can ask.
//
//   given     state        everything, as `desktop.state` gives it
//             time         {hours, minutes, text}
//             open         the name of the view that is open ("" none)
//             room         {start, end}: what is taken at the bar's ends
//   lists     windows, workspaces, programs, notices
//   verbs     every operation of the desktop's catalog, by its name; `interface.open` {view}, `interface.close`
export module odesk.shell:layers;

import std;
import omui.view;
import workbench;
import :desk;
import :ways;

export namespace odesk::shell {

struct Options {
    std::vector<std::filesystem::path> plugins;       // directories of them, each found and enabled
    double                             bar { 36 };    // how high the bar is, logical pixels
    // The time of day, for who shows it; as the system has it.
    std::function<std::chrono::local_seconds()> clock;
};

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
    // What did not work, a line each, as it is found: a plugin's view that does not read, a request that was refused.
    [[nodiscard]] const std::vector<std::string>& troubles() const;
    [[nodiscard]] workbench::PluginHost& plugins();

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace odesk::shell
