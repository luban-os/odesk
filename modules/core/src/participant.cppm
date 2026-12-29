// odesk.participant: what an agent does as by a hand, moment by moment: its pointer comes there, a button goes down and up, a
// key is struck. What each does to a program is odesk.core's; here is the order of them, and how a hand goes along.
export module odesk.participant;

import std;
import odesk.core;
import opensal.keys;

export namespace odesk::participant {

struct Moment {
    enum class What : std::uint8_t { to, button, scroll, key, text } what { What::to };
    double        x { 0 }, y { 0 };                   // where to; or how far it scrolls
    std::uint32_t code { 0 };                         // of a button or a key
    bool          down { false }, rests { false };    // it goes down; the next comes a moment later
    std::string   text;
};

// The moments of a step, for a pointer that is at `x`, `y`, and the keys of this layout.
std::deque<Moment> moments(const Act::Step& step, double x, double y, const opensal::keys::Layout& layout);
std::string_view   name_of(const Act::Step& step);

// The key that writes a symbol here: where this layout has it, else where it is in the United States.
std::optional<opensal::keys::Stroke> stroke_of(std::uint32_t symbol, const opensal::keys::Layout& layout);

}  // namespace odesk::participant

module :private;

namespace odesk::participant {

namespace mod = opensal::mod;
using What = Moment::What;

constexpr int kAlong = 10;                            // places that a hand which holds something passes on its way
constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 4> kHeld{{{mod::ctrl, 29}, {mod::shift, 42}, {mod::alt, 56}, {mod::super, 125}}};

std::optional<opensal::keys::Stroke> stroke_of(std::uint32_t symbol, const opensal::keys::Layout& layout) {
    for (const bool shift : {false, true})
        for (std::uint32_t code = 1; code < 128; ++code)
            if (layout.symbol(code, shift ? mod::shift : 0) == symbol) return opensal::keys::Stroke{code, shift};
    return opensal::keys::stroke_of(symbol);
}

std::string_view name_of(const Act::Step& step) {
    constexpr std::array<std::string_view, std::variant_size_v<Act::Step>> kNames{"point", "press", "drag", "scroll", "key", "text"};
    return kNames[step.index()];
}

std::deque<Moment> moments(const Act::Step& step, double x, double y, const opensal::keys::Layout& layout) {
    std::deque<Moment> all;
    const auto button = [&](std::uint32_t code, bool down) { all.push_back({.what = What::button, .code = code, .down = down, .rests = true}); };
    const auto key = [&](std::uint32_t code, bool down) { all.push_back({.what = What::key, .code = code, .down = down}); };
    std::visit([&]<class S>(const S& of) {
        if constexpr (std::same_as<S, Act::Point>) all.push_back({.x = of.x, .y = of.y, .rests = true});
        else if constexpr (std::same_as<S, Act::Press>)
            for (int i = 0; i < of.times; ++i) button(of.button, true), button(of.button, false);
        else if constexpr (std::same_as<S, Act::Drag>) {
            button(of.button, true);
            for (int i = 1; i <= kAlong; ++i) all.push_back({.x = std::lerp(x, of.x, i / double{kAlong}), .y = std::lerp(y, of.y, i / double{kAlong}), .rests = true});
            button(of.button, false);
        } else if constexpr (std::same_as<S, Act::Scroll>) all.push_back({.what = What::scroll, .x = of.right, .y = of.down, .rests = true});
        else if constexpr (std::same_as<S, Act::Key>) {
            const auto stroke = stroke_of(of.symbol, layout);
            if (!stroke) return;
            const auto held = of.modifiers | (stroke->shift ? mod::shift : 0);
            for (const auto& [modifier, code] : kHeld)
                if (held & modifier) key(code, true);
            key(stroke->code, true), key(stroke->code, false);
            for (const auto& [modifier, code] : kHeld | std::views::reverse)
                if (held & modifier) key(code, false);
        } else all.push_back({.what = What::text, .text = of.text});
    }, step);
    return all;
}

}  // namespace odesk::participant
