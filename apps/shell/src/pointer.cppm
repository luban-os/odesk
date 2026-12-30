// odesk.shell:pointer — the person's pointer as a view (`desk/pointer`). It is drawn here without a window, at the density of
// each screen, and given to the desktop as pictures: the displays' provider moves them, so a hand that moves waits for no frame.
//
//   given     pointer      {name, pressed, sought, ink}: opensal's name for what it is; something is pressed; a person shakes it,
//                          looking for it; the colour of the agent whose it is, none for the person's
//   node      `pointer.hot`: the place of it that points; the view's top left where there is none
//
// Each name is drawn at rest first, so that the desktop goes from one to another by itself. The way there is drawn as it goes,
// frame after frame in the place of the one at rest. A name the view draws nothing for is the system's own. An agent's is the
// same view in its colour, drawn by who draws the agents (omui's agent presence).
export module odesk.shell:pointer;

import std;
import omui.core;
import omui.view;
import mrender.raster;
import workbench;
import :desk;

export namespace odesk::shell {

class PointerView {
public:
    static constexpr float kSide = 128;               // of what the view is drawn upon, logical pixels

    // `clock`: the runtime between whose frames it is drawn, and whose theme it has. Both outlive it.
    PointerView(omui::Runtime& clock, workbench::PluginHost& plugins, std::function<void(std::string)> trouble);
    ~PointerView();
    PointerView(const PointerView&) = delete;
    PointerView& operator=(const PointerView&) = delete;

    void meets(Desk& desk);
    // The densities of the screens there are.
    void upon(std::vector<double> scales);
    void told(const PointerNow& now);
    // The view may be another, or its colours: it is drawn again.
    void again();
    // An agent's, at rest, in its colour; none: no plugin draws one that can be seen so. `another`: when this may be other.
    struct Agents {
        int                                 width { 0 }, height { 0 };
        std::vector<mrender::raster::Rgba8> pixels;
        double                              scale { 1 };       // of its pixels to a logical one
        int                                 hot_x { 0 }, hot_y { 0 };
    };
    std::optional<Agents> of(std::string_view ink) const;
    void on_another(std::function<void()> told);
    // Whether the views of a plugin would stand here.
    std::expected<void, std::string> shows(const omui::app::Manifest& app, const std::filesystem::path& directory);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace odesk::shell
