module odesk.shell;

import std;
import mlibs.base64;
import mlibs.quote;
import omui.app.view;
import omui.core;
import omui.host.headless;
import omui.theme;
import omui.view;
import workbench;

namespace odesk::shell {

namespace {

using omui::Value;

constexpr std::string_view kPlace = "desk/pointer";
// opensal's names for what a pointer is (§6.5); of `none` there is nothing to draw.
constexpr std::array<std::string_view, 15> kNames{"default", "text", "pointer", "grab", "grabbing", "move", "ew-resize", "ns-resize", "nwse-resize", "nesw-resize", "crosshair", "wait", "progress", "not-allowed", "help"};
constexpr double kRate = 60;                           // pictures a second of what moves
constexpr int   kSettles = 90;                        // frames a view at rest may take to come to it
constexpr int   kLeast = 24;                          // logical square pixels of a pointer that are solid
constexpr double kApart = 0.4;                        // … and how far its light and its dark are apart, of 1

Value value_of(std::string_view name, bool pressed, bool sought, std::string_view ink = {}) { return Value{}.set("name", std::string(name)).set("pressed", pressed).set("sought", sought).set("ink", std::string(ink)); }

// The view upon a ground nothing is drawn on, at one density.
struct Drawing {
    omui::Signal<Value> pointer = omui::signal<Value>(value_of("default", false, false));
    omui::Headless      host;
    omui::app::Places   places;

    Drawing(omui::Runtime& like, workbench::PluginHost& plugins, double scale, bool rests, const std::function<void(std::string)>& trouble)
        : host{{.size = {PointerView::kSide, PointerView::kSide}, .scale = static_cast<float>(scale), .background = omui::Color::transparent(), .theme = like.theme(), .fonts = &like.fonts(), .reduce_motion = rests || like.reduce_motion(), .parallel_raster = false}},
          places{host.runtime(), plugins, {.which = {std::string(kPlace)},
                                           .gives = [this](std::string_view name) -> std::optional<omui::Signal<Value>> { return name == "pointer" ? std::optional(pointer) : std::nullopt; },
                                           .models = {}, .asks = {}, .trouble = trouble, .keeps = false}} {
        host.mount("main", omui::stack({.id = "pointer.view", .width = mlibs::layout::Length::percent(100), .height = mlibs::layout::Length::percent(100)}, {omui::dynamic([this] { return places.at(kPlace); })}));
    }
    // A frame that shows what it was given last: the timer or the request this is done in may have a batch open.
    omui::FrameOutput step() { return omui::settle_effects(), host.step(); }
    // Frames until nothing moves.
    void settles() {
        for (int n = 0; n < kSettles && step().animating; ++n) {}
    }
    void rests_as(std::string_view name, bool pressed = false, bool sought = false, std::string_view ink = {}) { pointer.set(value_of(name, pressed, sought, ink)), settles(); }

    // What is drawn now: from the first to the last pixel with something on it, and the place that points.
    struct Drawn { int left, top, right { 0 }, bottom { 0 }, hot_x, hot_y; };
    Drawn drawn() {
        const auto& all = host.pixels();
        const auto  at = host.bounds("pointer.hot");
        const auto  of = [&](float place, int most) { return std::clamp(static_cast<int>(std::floor(place * host.options().scale + 0.01f)), 0, most - 1); };
        Drawn       out{.left = all.width(), .top = all.height(), .hot_x = of(at.x, all.width()), .hot_y = of(at.y, all.height())};
        for (int y = 0; y < all.height(); ++y)
            for (int x = 0; x < all.width(); ++x)
                if (all.at(x, y).a) out = {std::min(out.left, x), std::min(out.top, y), std::max(out.right, x + 1), std::max(out.bottom, y + 1), out.hot_x, out.hot_y};
        return out;
    }
    // Why nobody could point with it, at rest; empty: one can, or nothing is drawn at all. A pointer is what everything else is
    // reached with, so this is asked before a person has it.
    std::string wrong() {
        const auto  in = drawn();
        const auto& all = host.pixels();
        if (in.right <= in.left) return {};
        double solid = 0, darkest = 1, lightest = 0;
        for (int y = in.top; y < in.bottom; ++y)
            for (int x = in.left; x < in.right; ++x) {
                const auto& pixel = all.at(x, y);
                if (pixel.a < 128) continue;
                const double light = (0.2126 * pixel.r + 0.7152 * pixel.g + 0.0722 * pixel.b) / pixel.a;
                ++solid, darkest = std::min(darkest, light), lightest = std::max(lightest, light);
            }
        const double scale = host.options().scale;
        if (solid < kLeast * scale * scale) return std::format("only {:.0f} square pixels of it are solid; a person sees it from {} on", solid / (scale * scale), kLeast);
        if (lightest - darkest < kApart) return "all of it is as light: upon a ground like it nobody sees it. Give it an edge, dark round light or light round dark";
        const int near = static_cast<int>(std::lround(2 * scale));
        if (in.hot_x < in.left - near || in.hot_x >= in.right + near || in.hot_y < in.top - near || in.hot_y >= in.bottom + near) return "`pointer.hot`, the place it points with, lies beside what is drawn";
        return {};
    }
    // That part of it, the place that points within; none: nothing is drawn.
    std::optional<PointerView::Agents> cut() {
        const auto& all = host.pixels();
        auto [left, top, right, bottom, hot_x, hot_y] = drawn();
        if (right <= left) return std::nullopt;
        left = std::min(left, hot_x), top = std::min(top, hot_y), right = std::max(right, hot_x + 1), bottom = std::max(bottom, hot_y + 1);
        PointerView::Agents out{.width = right - left, .height = bottom - top, .scale = host.options().scale, .hot_x = hot_x - left, .hot_y = hot_y - top};
        out.pixels.reserve(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
        for (int y = top; y < bottom; ++y) out.pixels.append_range(std::span(all.row(y) + left, static_cast<std::size_t>(out.width)));
        return out;
    }
    // As `interface.pointers` has it; empty: nothing is drawn.
    std::string picture(std::string_view name) {
        const auto of = cut();
        if (!of) return {};
        std::vector<std::uint8_t> bytes;
        bytes.reserve(of->pixels.size() * 4);
        for (const auto& pixel : of->pixels) bytes.append_range(std::array{pixel.b, pixel.g, pixel.r, pixel.a});
        return std::format(R"({{"name":{},"size":[{},{}],"hot":[{},{}],"base64":"{}"}})", mlibs::quote::json(name), of->width, of->height, of->hot_x, of->hot_y, mlibs::base64::encode(bytes));
    }
};

}  // namespace

struct PointerView::State : std::enable_shared_from_this<PointerView::State> {
    omui::Runtime&                          clock;
    workbench::PluginHost&                  plugins;
    std::function<void(std::string)>        trouble;
    Desk*                                   desk { nullptr };
    std::vector<double>                     scales;
    std::map<double, std::unique_ptr<Drawing>> still;                      // for each density, what does not move
    std::unique_ptr<Drawing>                live;                          // … and at that of the screen it is upon, what does
    std::map<std::pair<double, std::string>, std::string> rest;            // the pictures at rest
    std::deque<std::pair<double, std::string>> left;                       // those still to be drawn
    bool                                    draws { false }, stood { false };
    std::function<void()>                   another;
    PointerNow                              now;
    std::string                             said;                          // the last of a way that was given, by its name
    std::string                             said_of;
    std::map<std::string, std::string, std::less<>> waits;                 // the next of each name, while the last are on their way
    bool                                    under_way { false }, ticks { false }, stale { false };

    State(omui::Runtime& clock, workbench::PluginHost& plugins, std::function<void(std::string)> trouble) : clock{clock}, plugins{plugins}, trouble{std::move(trouble)} {}

    [[nodiscard]] bool stands() const { return live && !live->places.at(kPlace).empty(); }
    void after(omui::seconds time, void (State::*does)()) {
        clock.ambient_after(time, [held = weak_from_this(), does] {
            if (const auto own = held.lock()) ((*own).*does)();
        });
    }
    std::string line(double scale, std::string_view pictures, bool whole) const {
        return std::format(R"({{"op":"interface.pointers","scale":{},"pictures":[{}],"whole":{},"moves":{}}})", scale, pictures, whole, !clock.reduce_motion());
    }

    void soon() {
        if (!std::exchange(stale, true)) after(omui::seconds(0), &State::again);
    }
    void again() {
        stale = false;
        stands_again();
        if (another) another();
    }
    void stands_again() {
        still.clear(), live.reset(), rest.clear(), left.clear(), said.clear(), said_of.clear(), waits.clear();
        if (!desk || scales.empty()) return;
        live = std::make_unique<Drawing>(clock, plugins, now.scale, false, trouble);
        live->pointer.set(value_of(now.name.empty() ? "default" : now.name, now.pressed, now.sought));
        live->places.stand(), live->settles();
        if (stands() || stood) desk->ask(line(now.scale, {}, true));       // what was given of another is none of this one
        stood = stands();
        if (!stood) return void(live.reset());
        // The one a person has before them first.
        for (const double scale : scales)
            for (const auto name : kNames) left.emplace_back(scale, name);
        std::ranges::stable_partition(left, [&](const auto& each) { return each.first == now.scale && each.second == now.name; });
        if (!std::exchange(draws, true)) after(omui::seconds(0), &State::draws_one);
    }
    // One at a time: between them the interface goes on.
    void draws_one() {
        draws = false;
        if (left.empty() || !desk) return;
        const auto [scale, name] = left.front();
        left.pop_front();
        auto& one = still[scale];
        if (!one) one = std::make_unique<Drawing>(clock, plugins, scale, true, trouble), one->places.stand();
        one->rests_as(name);
        if (const auto why = one->wrong(); !why.empty()) trouble(std::format("the pointer `{}` is the system's: {}", name, why));
        else if (auto drawn = one->picture(name); !drawn.empty()) {
            if (scale != now.scale || name != said_of) desk->ask(line(scale, drawn, false));
            rest.insert_or_assign({scale, name}, std::move(drawn));
        }
        if (left.empty()) still.clear();                                   // drawn; until something is other
        else draws = true, after(omui::seconds(0), &State::draws_one);
    }

    void told(const PointerNow& next) {
        if (stood && (next.name != now.name || next.scale != now.scale)) rests();
        if (std::exchange(now, next).scale != next.scale) live.reset();
        if (!stood || now.name.empty()) return;
        if (!live) live = std::make_unique<Drawing>(clock, plugins, now.scale, false, trouble), live->places.stand(), live->settles();
        live->pointer.set(value_of(now.name, now.pressed, now.sought));
        if (!std::exchange(ticks, true)) goes_on();
    }
    // The one that was under way is as it is at rest again, for the next time.
    void rests() {
        if (said_of.empty()) return;
        const auto at_rest = rest.find({now.scale, said_of});
        if (at_rest != rest.end() && at_rest->second != said) gives(said_of, at_rest->second);
        said.clear(), said_of.clear();
    }
    void goes_on() {
        ticks = false;
        if (!live || now.name.empty()) return;
        const auto out = live->step();
        if (auto drawn = live->picture(now.name); !drawn.empty() && (drawn != said || said_of != now.name)) {
            const auto at_rest = rest.find({now.scale, now.name});
            if (said_of == now.name || at_rest == rest.end() || at_rest->second != drawn) gives(now.name, drawn);
            said = std::move(drawn), said_of = now.name;
        }
        if (out.animating) ticks = true, after(clock.ambient_frame(kRate) - omui::seconds(0.002), &State::goes_on);
    }
    // Of a way only the latest: one that is slow to be taken is left out.
    void gives(const std::string& name, const std::string& picture) {
        waits.insert_or_assign(name, picture);
        if (!under_way) goes();
    }
    void goes() {
        under_way = !waits.empty();
        if (!under_way) return;
        std::string all;
        for (const auto& [name, picture] : std::exchange(waits, {})) all += (all.empty() ? "" : ",") + picture;
        desk->ask(line(now.scale, all, false), [held = weak_from_this()](const Answer& answer) {
            const auto own = held.lock();
            if (!own) return;
            if (!answer.done) own->trouble(answer.error);
            own->goes();
        });
    }
};

PointerView::PointerView(omui::Runtime& clock, workbench::PluginHost& plugins, std::function<void(std::string)> trouble) : state_{std::make_shared<State>(clock, plugins, std::move(trouble))} {
    // Another plugin, or another version of one: at the next frame, once whoever changes them is done.
    plugins.on_apps([held = std::weak_ptr(state_)] {
        if (const auto own = held.lock()) own->soon();
    });
}
PointerView::~PointerView() = default;

void PointerView::meets(Desk& desk) { state_->desk = &desk; }
void PointerView::upon(std::vector<double> scales) {
    std::ranges::sort(scales);
    scales.erase(std::ranges::unique(scales).begin(), scales.end());
    if (std::exchange(state_->scales, scales) != scales) again();
}
void PointerView::told(const PointerNow& now) { state_->told(now); }
void PointerView::again() { state_->soon(); }
void PointerView::on_another(std::function<void()> told) { state_->another = std::move(told); }
std::optional<PointerView::Agents> PointerView::of(std::string_view ink) const {
    if (!state_->stood) return std::nullopt;
    Drawing one(state_->clock, state_->plugins, state_->clock.scale(), true, state_->trouble);
    one.places.stand();
    one.rests_as(kNames.front(), false, false, ink);
    return one.wrong().empty() ? one.cut() : std::nullopt;
}
std::expected<void, std::string> PointerView::shows(const omui::app::Manifest& app, const std::filesystem::path& directory) {
    Drawing one(state_->clock, state_->plugins, 1, true, state_->trouble);
    if (auto would = one.places.shows(app, directory); !would) return would;
    if (!std::ranges::contains(omui::app::views_of(app), kPlace, &omui::app::Placed::place)) return {};
    // It runs by now, so it is drawn: as every name, and as what is pressed and looked for.
    one.places.stand();
    const auto as = [&](std::string_view name, bool pressed, bool sought) -> std::expected<void, std::string> {
        one.rests_as(name, pressed, sought);
        const auto why = one.wrong();
        return why.empty() ? std::expected<void, std::string>{} : std::unexpected(std::format("the pointer `{}`{}: {}", name, pressed ? ", pressed" : sought ? ", looked for" : "", why));
    };
    for (const auto name : kNames)
        if (auto well = as(name, false, false); !well) return well;
    return as(kNames.front(), true, false).and_then([&] { return as(kNames.front(), false, true); });
}

}  // namespace odesk::shell
