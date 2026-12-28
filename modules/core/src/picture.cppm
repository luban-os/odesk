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
// A region as rectangles of which no two overlap: what of `more` is not in it yet is added, so nothing is drawn twice.
void add(std::vector<Rect>& region, const Rect& more, std::size_t from = 0);

struct Pixels {
    const std::uint32_t* first { nullptr };
    std::uint32_t        across { 0 };             // pixels from one row to the next
    std::int32_t         width { 0 }, height { 0 };
    const std::uint8_t*  blocks { nullptr };       // of squares of kBlock, row after row: 0 where nothing is there. None: it is not known
};
inline constexpr std::int32_t kBlock = 64;
inline std::int32_t blocks_across(std::int32_t width) { return (width + kBlock - 1) / kBlock; }
// Which of them have something, looked at anew within `only`.
void look_at_blocks(std::vector<std::uint8_t>& blocks, const Pixels& of, const Rect& only);

// Pixels that lie elsewhere, a part of a row at a time, asked by several threads: read once, straight to where they are seen.
using Rows = std::function<void(std::int32_t x, std::int32_t y, std::span<std::uint32_t> into)>;

// One thing seen: a colour, or a picture at its size or drawn smaller or larger to the size of its place.
struct Piece {
    Rect                  at;                      // upon the whole
    std::uint32_t         colour { 0 };            // beneath the picture, or instead of one
    std::optional<Pixels> pixels;
    const Rows*           rows { nullptr };        // instead of `pixels`, of an opaque picture at its size
    bool                  opaque { true };         // whatever the picture's opacity says
    double                opacity { 1 };           // of all of it, above what lies beneath
};

// Threads that draw a large picture together; none run until there is one.
class Together {
public:
    Together();
    ~Together();
    // `does` for each number below `parts`, here and on the others; it returns when all are done.
    void each(std::int32_t parts, const std::function<void(std::int32_t)>& does);
    std::int32_t threads() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

// The pieces upon `into`, which is `width` pixels across, within `only`. What an opaque one hides is not drawn.
void draw(std::span<const Piece> back_to_front, std::uint32_t* into, std::int32_t width, const Rect& only, Together* together = nullptr);

}  // namespace odesk::picture

module :private;

namespace odesk::picture {

Rect meet(const Rect& one, const Rect& other) {
    const auto x = std::max(one.x, other.x), y = std::max(one.y, other.y);
    return {x, y, std::max(0, std::min(one.x + one.width, other.x + other.width) - x), std::max(0, std::min(one.y + one.height, other.y + other.height) - y)};
}

void add(std::vector<Rect>& region, const Rect& more, std::size_t from) {
    if (none(more)) return;
    for (auto at = from; at < region.size();) {
        const auto there = region[at], both = meet(there, more);
        if (none(both)) {
            ++at;
        } else if (both == there) {
            region.erase(region.begin() + static_cast<std::ptrdiff_t>(at));    // covered by what comes
        } else {
            // Around what is there: above, below, and beside it.
            add(region, {more.x, more.y, more.width, both.y - more.y}, at + 1);
            add(region, {more.x, both.y + both.height, more.width, more.y + more.height - both.y - both.height}, at + 1);
            add(region, {more.x, both.y, both.x - more.x, both.height}, at + 1);
            add(region, {both.x + both.width, both.y, more.x + more.width - both.x - both.width, both.height}, at + 1);
            return;
        }
    }
    region.push_back(more);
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

// A pixel with so much of its opacity, in 256ths.
std::uint32_t faded(std::uint32_t pixel, std::uint32_t much) {
    return (((pixel >> 8 & 0xff00ff) * much + 0x800080) & 0xff00ff00) | (((pixel & 0xff00ff) * much + 0x800080) >> 8 & 0xff00ff);
}

bool hides(const Piece& piece) { return piece.opacity >= 1 && (piece.rows || (piece.pixels && piece.pixels->first) ? piece.opaque : piece.colour >> 24 == 255); }

void upon(const Piece& piece, std::uint32_t* into, std::int32_t width, const Rect& part) {
    const auto& pixels = piece.pixels;
    const auto  much   = static_cast<std::uint32_t>(std::lround(std::clamp(piece.opacity, 0.0, 1.0) * 256));
    const auto  row_of = [&](std::int32_t y) { return into + std::ptrdiff_t{width} * y + part.x; };
    if (piece.rows) {
        for (auto y = part.y; y < part.y + part.height; ++y) {
            const auto to = std::span(row_of(y), static_cast<std::size_t>(part.width));
            (*piece.rows)(part.x - piece.at.x, y - piece.at.y, to);
            for (auto& pixel : to) pixel |= 0xff000000;
        }
        return;
    }
    if (!pixels || !pixels->first || pixels->width <= 0 || pixels->height <= 0) {
        const auto colour = much == 256 ? piece.colour : faded(piece.colour, much);
        for (auto y = part.y; y < part.y + part.height; ++y) {
            auto* const to = row_of(y);
            if (colour >> 24 == 255) std::fill_n(to, part.width, colour);
            else
                for (std::int32_t x = 0; x < part.width; ++x) to[x] = over(colour, to[x]);
        }
        return;
    }
    const auto put = [&](std::uint32_t& to, std::uint32_t pixel) {
        if (piece.opaque) pixel |= 0xff000000;
        to = over(much == 256 ? pixel : faded(pixel, much), to);
    };
    if (pixels->width == piece.at.width && pixels->height == piece.at.height) {
        for (auto y = part.y; y < part.y + part.height; ++y) {
            auto* const       to = row_of(y);
            const auto* const from = pixels->first + std::size_t{pixels->across} * static_cast<std::size_t>(y - piece.at.y) + (part.x - piece.at.x);
            if (piece.opaque && much == 256) {
                for (std::int32_t x = 0; x < part.width; ++x) to[x] = from[x] | 0xff000000;
                continue;
            }
            const auto* const blocks = pixels->blocks ? pixels->blocks + std::ptrdiff_t{blocks_across(pixels->width)} * ((y - piece.at.y) / kBlock) : nullptr;
            for (std::int32_t x = 0; x < part.width;) {
                const auto column = part.x - piece.at.x + x;
                const auto next = std::min(part.width, x + kBlock - column % kBlock);
                if (blocks && !blocks[column / kBlock]) { x = next; continue; }
                for (; x < next; ++x) put(to[x], from[x]);
            }
        }
        return;
    }
    const auto cell = [](std::int32_t at, std::int32_t of, std::int32_t size) {
        const auto first = static_cast<std::int32_t>(std::int64_t{at} * size / of);
        return std::pair{first, std::max(first + 1, static_cast<std::int32_t>(std::int64_t{at + 1} * size / of))};
    };
    for (auto y = part.y; y < part.y + part.height; ++y) {
        auto* const to = row_of(y);
        const auto [top, bottom] = cell(y - piece.at.y, piece.at.height, pixels->height);
        for (std::int32_t x = 0; x < part.width; ++x) {
            const auto [left, right] = cell(part.x + x - piece.at.x, piece.at.width, pixels->width);
            put(to[x], mean(*pixels, left, top, right, bottom));
        }
    }
}

// From the front: what lies behind an opaque piece is drawn around it alone.
void paint(std::span<const Piece> pieces, std::uint32_t* into, std::int32_t width, const Rect& only) {
    while (!pieces.empty() && !none(only)) {
        const auto& piece = pieces.back();
        const auto  behind = pieces.first(pieces.size() - 1);
        const auto  part = meet(piece.at, only);
        if (none(part) || piece.opacity <= 0) {
            pieces = behind;
            continue;
        }
        if (hides(piece)) {
            paint(behind, into, width, {only.x, only.y, only.width, part.y - only.y});
            paint(behind, into, width, {only.x, part.y + part.height, only.width, only.y + only.height - part.y - part.height});
            paint(behind, into, width, {only.x, part.y, part.x - only.x, part.height});
            paint(behind, into, width, {part.x + part.width, part.y, only.x + only.width - part.x - part.width, part.height});
        } else paint(behind, into, width, only);
        return upon(piece, into, width, part);
    }
}

}  // namespace

void look_at_blocks(std::vector<std::uint8_t>& blocks, const Pixels& of, const Rect& only) {
    const auto across = blocks_across(of.width), down = blocks_across(of.height);
    const auto part = meet(only, {0, 0, of.width, of.height});
    blocks.resize(static_cast<std::size_t>(across) * static_cast<std::size_t>(down), 1);
    if (none(part)) return;
    for (auto row = part.y / kBlock; row <= (part.y + part.height - 1) / kBlock; ++row)
        for (auto column = part.x / kBlock; column <= (part.x + part.width - 1) / kBlock; ++column) {
            const auto    right = std::min(of.width, (column + 1) * kBlock), bottom = std::min(of.height, (row + 1) * kBlock);
            std::uint32_t any = 0;
            for (auto y = row * kBlock; y < bottom && !any; ++y)
                for (auto x = column * kBlock; x < right; ++x) any |= of.first[std::size_t{of.across} * static_cast<std::size_t>(y) + static_cast<std::size_t>(x)];
            blocks[static_cast<std::size_t>(row * across + column)] = any != 0;
        }
}

struct Together::State {
    std::mutex                                mutex;
    std::condition_variable                   comes, done;
    const std::function<void(std::int32_t)>*  does { nullptr };
    std::int32_t                              next { 0 }, parts { 0 }, busy { 0 };
    bool                                      ends { false };
    std::vector<std::jthread>                 threads;

    // Parts are taken until there is none; `held` is held when it returns.
    void takes(std::unique_lock<std::mutex>& held) {
        while (next < parts) {
            const auto part = next++;
            ++busy;
            held.unlock();
            (*does)(part);
            held.lock();
            if (--busy == 0 && next >= parts) done.notify_all();
        }
    }
    void works() {
        std::unique_lock held{mutex};
        while (true) {
            comes.wait(held, [&] { return ends || next < parts; });
            if (ends) return;
            takes(held);
        }
    }
};
Together::Together() : state_{std::make_unique<State>()} {}
Together::~Together() {
    {
        const std::lock_guard held{state_->mutex};
        state_->ends = true;
    }
    state_->comes.notify_all();
}
std::int32_t Together::threads() const { return static_cast<std::int32_t>(std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u)); }
void Together::each(std::int32_t parts, const std::function<void(std::int32_t)>& does) {
    auto&            state = *state_;
    std::unique_lock held{state.mutex};
    while (std::ssize(state.threads) < threads() - 1) state.threads.emplace_back([&state] { state.works(); });
    state.does = &does, state.next = 0, state.parts = parts;
    state.comes.notify_all();
    state.takes(held);
    state.done.wait(held, [&] { return state.busy == 0; });
    state.does = nullptr, state.parts = 0;
}

void draw(std::span<const Piece> back_to_front, std::uint32_t* into, std::int32_t width, const Rect& only, Together* together) {
    constexpr std::int32_t kAlone = 1 << 18;       // pixels one thread draws sooner than others come
    if (!together || none(only) || std::int64_t{only.width} * only.height < kAlone) return paint(back_to_front, into, width, only);
    const auto parts = std::min(only.height, together->threads() * 4);
    together->each(parts, [&](std::int32_t part) {
        const auto from = only.height * part / parts, to = only.height * (part + 1) / parts;
        paint(back_to_front, into, width, {only.x, only.y + from, only.width, to - from});
    });
}

}  // namespace odesk::picture
