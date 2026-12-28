// What a frame costs the desktop: a program's picture read into memory of its own, and all that is seen put together from it.
// Said, not judged, but for one thing: what lies beneath an opaque picture costs nothing.
import std;
import mcpplibs.mtest;
import odesk.picture;
import openhal.link;

using namespace mcpplibs::mtest;
namespace picture = odesk::picture;
namespace link = openhal::link;

namespace {

double median_ms(const std::function<void()>& does) {
    std::vector<double> all;
    for (int i = 0; i < 15; ++i) {
        const auto from = std::chrono::steady_clock::now();
        does();
        all.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    std::ranges::sort(all);
    return all[all.size() / 2];
}

}  // namespace

UTest Cost__AFrameOfAWindowThatCoversTheScreen{"Cost.AFrameOfAWindowThatCoversTheScreen", tag{"cost"}, [] {
    for (const auto& [width, height] : {std::pair{1920, 1080}, {3840, 2160}}) {
        const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        const auto unit = link::Shared::unit();
        const auto given = link::Shared::make((pixels * 4 + unit - 1) / unit * unit);
        expect(fatal(given.has_value()));
        std::ranges::fill((*given)->bytes(), std::byte{0x40});
        std::vector<std::uint32_t> own(pixels), layer(pixels), into(pixels);
        const picture::Rect        whole{0, 0, width, height};
        const picture::Rows        rows = [&](std::int32_t x, std::int32_t y, std::span<std::uint32_t> to) { (void)(*given)->read((static_cast<std::uint64_t>(y) * static_cast<std::uint64_t>(width) + static_cast<std::uint64_t>(x)) * 4, std::as_writable_bytes(to)); };
        const picture::Pixels      over{layer.data(), static_cast<std::uint32_t>(width), width, height};
        std::vector<std::uint8_t>  blocks;
        std::fill_n(layer.begin(), static_cast<std::size_t>(width) * 36, 0x80402010u);      // a bar upon an interface's empty layer
        picture::look_at_blocks(blocks, over, whole);
        auto seen = over;
        seen.blocks = blocks.data();
        const picture::Piece              window{.at = whole, .rows = &rows}, bar{.at = whole, .pixels = seen, .opaque = false};
        const std::vector<picture::Piece> alone{window}, all{{.at = whole, .colour = 0xff202020}, {.at = whole, .colour = 0xff303030}, window}, with_bar{window, bar};
        picture::Together                 together;
        const double single = median_ms([&] { picture::draw(alone, into.data(), width, whole); });
        const double one = median_ms([&] { picture::draw(alone, into.data(), width, whole, &together); });
        const double three = median_ms([&] { picture::draw(all, into.data(), width, whole, &together); });
        const double barred = median_ms([&] { picture::draw(with_bar, into.data(), width, whole, &together); });
        std::println("{}x{}: a window {:.2f} ms on one thread, {:.2f} ms on {}; with two grounds beneath {:.2f} ms; with a bar above {:.2f} ms", width, height, single, one, together.threads(), three, barred);
        picture::draw(alone, into.data(), width, whole, &together);
        expect(into.front() == 0xff404040u && into.back() == 0xff404040u);
        expect(three < one * 1.6 + 1) << "what nobody sees is not drawn";
    }
}};
