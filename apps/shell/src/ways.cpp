module odesk.shell;

import std;
import hanim.core;

namespace odesk::shell {

namespace {

// A window goes straight, and takes from a seventh to two fifths of a second.
constexpr hanim::TravelRules kWay{.bend = 0, .bow = 0, .size = 240, .least = hanim::seconds{0.14}, .most = hanim::seconds{0.4}};
constexpr double             kAppears = 0.16, kSmaller = 0.04;

double eased(double part) { return 1 - (1 - part) * (1 - part) * (1 - part); }

}  // namespace

void Ways::told(const Facts& facts, double now) {
    const hanim::seconds at{now};
    std::erase_if(ways_, [&](const auto& one) { return std::ranges::none_of(facts.windows, [&](const auto& w) { return w.id == one.first; }); });
    for (const auto& w : facts.windows) {
        const hanim::Vec2 corner{w.at.x, w.at.y}, across{w.at.width, w.at.height};
        auto&             way = ways_[w.id];
        if (!w.shown) {
            way = {};
            continue;
        }
        if (!way.shown) {
            way = {.corner = hanim::Travel::standing(corner), .across = hanim::Travel::standing(across), .from = now, .appears = less_ ? 0 : kAppears, .shown = true};
            still_ = std::max(still_, now + way.appears);
            continue;
        }
        if (less_ || w.held) way.corner = hanim::Travel::standing(corner), way.across = hanim::Travel::standing(across);
        else {
            if (way.corner.to() != corner) way.corner = way.corner.onward(at, corner, kWay);
            if (way.across.to() != across) way.across = way.across.onward(at, across, kWay);
        }
        still_ = std::max({still_, way.corner.arrives().count(), way.across.arrives().count()});
    }
}

std::vector<Drawn> Ways::at(double now) const {
    const hanim::seconds at{now};
    std::vector<Drawn>   out;
    for (const auto& [id, way] : ways_) {
        if (!way.shown) continue;
        const double there = way.appears > 0 ? std::clamp((now - way.from) / way.appears, 0.0, 1.0) : 1.0;
        if (there >= 1 && at >= way.corner.arrives() && at >= way.across.arrives()) continue;
        const auto   corner = way.corner.at(at), across = way.across.at(at);
        const double smaller = kSmaller * (1 - eased(there));
        out.push_back({.window = id, .at = {corner.x + across.x * smaller / 2, corner.y + across.y * smaller / 2, across.x * (1 - smaller), across.y * (1 - smaller)}, .opacity = eased(there)});
    }
    return out;
}

}  // namespace odesk::shell
