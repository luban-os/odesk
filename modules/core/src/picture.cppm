// odesk.picture: the plain picture of a desktop -- plain rectangles and programs' pictures put together, back to front, and
// drawn again only where something is other than it was. Pixels are blue, green, red and opacity, colours multiplied by it,
// as opensal's are. It knows nothing of windows: what is where is given to it.
export module odesk.picture;

import std;
export import openhal.display;

export namespace odesk::picture {

using openhal::display::Rect;

Rect meet(const Rect& one, const Rect& other);
inline bool none(const Rect& rect) { return rect.width <= 0 || rect.height <= 0; }

// Somebody's pixels. Whoever they belong to may write them at any time: each is read once.
struct Pixels {
    const std::uint32_t* first { nullptr };
    std::uint32_t        across { 0 };             // pixels from one row to the next
    std::int32_t         width { 0 }, height { 0 };
};

// One thing seen: a colour, or a picture at its size or drawn smaller or larger to the size of its place.
struct Piece {
    Rect                  at;                      // upon the whole
    std::uint32_t         colour { 0 };            // beneath the picture, or instead of one
    std::optional<Pixels> pixels;
    bool                  opaque { true };         // whatever the picture's opacity says
};

// The pieces upon `into`, which is `width` pixels across, within `only`.
void draw(std::span<const Piece> back_to_front, std::uint32_t* into, std::int32_t width, const Rect& only);

}  // namespace odesk::picture

module :private;

namespace odesk::picture {

Rect meet(const Rect& one, const Rect& other) {
    const auto x = std::max(one.x, other.x), y = std::max(one.y, other.y);
    return {x, y, std::max(0, std::min(one.x + one.width, other.x + other.width) - x), std::max(0, std::min(one.y + one.height, other.y + other.height) - y)};
}

namespace {

std::uint32_t over(std::uint32_t pixel, std::uint32_t beneath) {
    const auto opaque = pixel >> 24;
    if (opaque == 255) return pixel;
    if (pixel == 0) return beneath;
    const auto left = 255 - opaque;
    const auto part = [&](int shift) { return std::min(255u, (pixel >> shift & 255) + ((beneath >> shift & 255) * left + 127) / 255) << shift; };
    return part(24) | part(16) | part(8) | part(0);
}

// The mean of a rectangle of a picture: what one pixel shows of a picture that is drawn smaller.
std::uint32_t mean(const Pixels& from, std::int32_t left, std::int32_t top, std::int32_t right, std::int32_t bottom) {
    std::array<std::uint64_t, 4> sum {};
    for (auto y = top; y < bottom; ++y)
        for (auto x = left; x < right; ++x) {
            const auto pixel = from.first[std::size_t{from.across} * static_cast<std::size_t>(y) + static_cast<std::size_t>(x)];
            for (std::size_t part = 0; part < 4; ++part) sum[part] += pixel >> (part * 8) & 255;
        }
    const auto count = static_cast<std::uint64_t>(right - left) * static_cast<std::uint64_t>(bottom - top);
    std::uint32_t out = 0;
    for (std::size_t part = 0; part < 4; ++part) out |= static_cast<std::uint32_t>((sum[part] + count / 2) / count) << (part * 8);
    return out;
}

void upon(const Piece& piece, std::uint32_t* into, std::int32_t width, const Rect& only) {
    const auto  part   = meet(piece.at, only);
    const auto& pixels = piece.pixels;
    if (none(part)) return;
    const bool as_it_is = pixels && pixels->width == piece.at.width && pixels->height == piece.at.height;
    for (auto y = part.y; y < part.y + part.height; ++y) {
        auto* const to = into + std::ptrdiff_t{width} * y;
        const auto  put = [&](std::int32_t x, std::uint32_t pixel) { to[x] = piece.opaque ? pixel | 0xff000000 : over(pixel, to[x]); };
        if (!pixels || !pixels->first || pixels->width <= 0 || pixels->height <= 0) {
            for (auto x = part.x; x < part.x + part.width; ++x) to[x] = over(piece.colour, to[x]);
            continue;
        }
        if (as_it_is) {
            const auto* const from = pixels->first + std::size_t{pixels->across} * static_cast<std::size_t>(y - piece.at.y) - piece.at.x;
            for (auto x = part.x; x < part.x + part.width; ++x) put(x, from[x]);
            continue;
        }
        const auto cell = [](std::int32_t at, std::int32_t of, std::int32_t size) {
            const auto first = static_cast<std::int32_t>(std::int64_t{at} * size / of);
            return std::pair{first, std::max(first + 1, static_cast<std::int32_t>(std::int64_t{at + 1} * size / of))};
        };
        const auto [top, bottom] = cell(y - piece.at.y, piece.at.height, pixels->height);
        for (auto x = part.x; x < part.x + part.width; ++x) {
            const auto [left, right] = cell(x - piece.at.x, piece.at.width, pixels->width);
            put(x, mean(*pixels, left, top, right, bottom));
        }
    }
}

}  // namespace

void draw(std::span<const Piece> back_to_front, std::uint32_t* into, std::int32_t width, const Rect& only) {
    for (const auto& piece : back_to_front) upon(piece, into, width, only);
}

}  // namespace odesk::picture
