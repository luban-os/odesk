// What a frame costs the desktop: a program's picture read into memory of its own, and all that is seen put together from it;
// and the whole way, from a program that has drawn to a provider that has shown. Said, not judged, but for one thing: what lies
// beneath an opaque picture costs nothing. With ODESK_COST=display the way ends at the system's own display (OPENHAL_DISPLAY),
// whose refreshes the frames keep to; else in memory.
import std;
import mcpplibs.mtest;
import odesk.core;
import odesk.picture;
import openhal.link;
import osal.client;
import osal.headless;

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

// (GCC 16 leaves this one's destructor, which a message holds, to whoever uses it.)
[[maybe_unused]] const std::map<std::string, std::string> kept_for_the_linker;

// The middle one, the slowest of a hundred, and how many a second.
std::string said(std::vector<double> all) {
    const double sum = std::ranges::fold_left(all, 0.0, std::plus{});
    std::ranges::sort(all);
    return std::format("{:.2f} ms, p99 {:.2f} ms, {:.0f} a second", all[all.size() / 2], all[all.size() * 99 / 100], 1000 * static_cast<double>(all.size()) / sum);
}

}  // namespace

UTest Cost__NothingIsDrawnTwice{"Cost.NothingIsDrawnTwice", tag{"cost"}, [] {
    const auto area = [](const std::vector<picture::Rect>& region) { return std::ranges::fold_left(region | std::views::transform([](const auto& r) { return std::int64_t{r.width} * r.height; }), std::int64_t{0}, std::plus{}); };
    std::vector<picture::Rect> region;
    picture::add(region, {0, 0, 100, 100}), picture::add(region, {0, 0, 100, 100}), picture::add(region, {10, 10, 5, 5});
    expect(region.size() == 1u && area(region) == 10000) << "what is there already";
    picture::add(region, {50, 50, 100, 100});
    expect(area(region) == 17500) << area(region);
    picture::add(region, {-10, -10, 300, 300}), picture::add(region, {5, 5, 0, 9});
    expect(region.size() == 1u && area(region) == 90000) << "one that covers them all";
    // Whatever comes in whatever order: every pixel once, and no two overlap.
    std::minstd_rand random{7};
    for (int round = 0; round < 50; ++round) {
        std::vector<picture::Rect> all;
        std::vector<bool>          there(64 * 64);
        for (int n = 0; n < 12; ++n) {
            const picture::Rect r{static_cast<int>(random() % 48), static_cast<int>(random() % 48), static_cast<int>(random() % 17), static_cast<int>(random() % 17)};
            picture::add(all, r);
            for (int y = r.y; y < r.y + r.height; ++y)
                for (int x = r.x; x < r.x + r.width; ++x) there[static_cast<std::size_t>(y * 64 + x)] = true;
        }
        expect(area(all) == std::ranges::count(there, true));
        for (std::size_t one = 0; one < all.size(); ++one)
            for (std::size_t other = one + 1; other < all.size(); ++other) expect(picture::none(picture::meet(all[one], all[other])));
    }
}};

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
        std::atomic<int>                  hidden = 0;
        const picture::Rows               beneath = [&](std::int32_t, std::int32_t, std::span<std::uint32_t>) { ++hidden; };
        const std::vector<picture::Piece> alone{window}, all{{.at = whole, .rows = &beneath}, {.at = whole, .rows = &beneath}, window}, with_bar{window, bar};
        picture::Together                 together;
        const double single = median_ms([&] { picture::draw(alone, into.data(), width, whole); });
        const double one = median_ms([&] { picture::draw(alone, into.data(), width, whole, &together); });
        const double three = median_ms([&] { picture::draw(all, into.data(), width, whole, &together); });
        const double barred = median_ms([&] { picture::draw(with_bar, into.data(), width, whole, &together); });
        std::println("{}x{}: a window {:.2f} ms on one thread, {:.2f} ms on {}; with two windows beneath {:.2f} ms; with a bar above {:.2f} ms", width, height, single, one, together.threads(), three, barred);
        picture::draw(alone, into.data(), width, whole, &together);
        expect(into.front() == 0xff404040u && into.back() == 0xff404040u);
        expect(hidden == 0) << "what nobody sees is not drawn";
    }
}};

UTest Cost__FramesFromAProgramToTheDisplay{"Cost.FramesFromAProgramToTheDisplay", tag{"cost"}, [] {
    using namespace std::chrono_literals;
    const char* const ends_at = std::getenv("ODESK_COST");
    const bool        display = ends_at && std::string_view{ends_at} == "display";
    for (const auto& [width, height] : {std::pair{1920u, 1080u}, {2560u, 1440u}, {3840u, 2160u}}) {
        osal::Headless person{{.width = width, .height = height, .paced = false}};
        auto           made = odesk::Desktop::upon(display ? osal::provided() : person.stage(), {.title = "odesk, measured", .width = width, .height = height});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        auto&        desktop = **made;
        std::jthread turns{[&](std::stop_token ends) { while (!ends.stop_requested() && desktop.turn(100ms)) {} }};
        auto         ends = link::End::pair();
        expect(fatal(ends.has_value()));
        desktop.admit(std::move(ends->second), {.name = "frames", .actor = {}, .confined = {}});
        const auto surfaces = osal::client::Surfaces::at(link::Provider{std::move(ends->first), nullptr});
        expect(fatal(surfaces.has_value())) << (surfaces ? "" : surfaces.error());
        {
            osal::client::Window window{*surfaces, {.title = "frames", .width = width, .height = height}};
            const auto           hears = [&](auto until) {
                for (const auto end = std::chrono::steady_clock::now() + 10s; !until() && std::chrono::steady_clock::now() < end;)
                    if (const auto message = (*surfaces)->wait(100ms)) window.hear(*message);
                return until();
            };
            expect(fatal(hears([&] { return window.ready(); }))) << "it is seen";
            expect(desktop.fullscreen(desktop.facts().windows.front().id, true));
            (void)hears([&] { return window.state().wide == width && window.state().high == height; });
            for (const bool whole : {true, false}) {
                std::vector<double> drawn, shown, between;
                auto                last = std::chrono::steady_clock::now();
                const auto          since = [](auto at) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count(); };
                for (std::uint32_t n = 0; n < 240; ++n) {
                    if (!hears([&] { return window.ready(); })) break;
                    const auto began = std::chrono::steady_clock::now();
                    const auto canvas = window.next();
                    if (!canvas) break;
                    const auto part = whole || n < 2 ? opensal::Rect{0, 0, static_cast<std::int32_t>(canvas->width), static_cast<std::int32_t>(canvas->height)} : opensal::Rect{100, 100, 400, 300};
                    for (std::int32_t y = part.y; y < part.y + part.height; ++y) std::fill_n(canvas->row(static_cast<std::uint32_t>(y)) + part.x, part.width, 0xff000000u | (n * 0x010203u & 0xffffffu));
                    const auto gave = std::chrono::steady_clock::now();
                    window.show({part});
                    if (!hears([&] { return !window.waits(); })) break;
                    if (n >= 40) drawn.push_back(std::chrono::duration<double, std::milli>(gave - began).count()), shown.push_back(since(gave)), between.push_back(since(last));
                    last = std::chrono::steady_clock::now();
                }
                expect(fatal(shown.size() == 200u));
                std::println("{}x{}, {}: drawn in {}; shown in {}; one after another {}", window.state().wide, window.state().high, whole ? "all of it" : "400x300 of it", said(drawn), said(shown), said(between));
            }
        }
        turns.request_stop(), desktop.wake();
    }
}};
