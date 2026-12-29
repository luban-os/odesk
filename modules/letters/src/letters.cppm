// odesk.letters: a line of text as a picture, in any language the machine has letters for: shaped by HarfBuzz, drawn by
// mrender on the CPU. What the core writes with.
//
//     options.writes = odesk::letters();
export module odesk.letters;

import std;
import odesk.core;

export namespace odesk {

// Lines `height` pixels high, in the interface's letters (Inter, and the machine's for what it has not). The fonts are read
// at the first line.
Writes letters();

}  // namespace odesk

module :private;

import mlibs.geom;
import mlibs.text;
import mlibs.text.harfbuzz;
import mrender.raster;
import mrender.text;
import mrender.vector;

namespace odesk {
namespace {

struct Pen {
    mlibs::text::FontCollection fonts { mlibs::text::harfbuzz::shaper() };
    mrender::text::GlyphCache   glyphs { fonts };
    std::mutex                  mutex;
    Pen() { (void)fonts.add_defaults(); }
};

}  // namespace

Writes letters() {
    return [pen = std::shared_ptr<Pen>{}](std::string_view text, std::int32_t height, std::uint32_t colour) mutable -> Written {
        if (text.empty() || height <= 0) return {{}, 0, std::max(height, 0)};
        if (!pen) pen = std::make_shared<Pen>();
        const std::lock_guard held{pen->mutex};
        // A line of a font is about a fifth higher than its letters are large.
        mlibs::text::ParagraphStyle style{.wrap = false};
        style.style.size = static_cast<float>(height) / 1.21f;
        style.style.weight = 500;
        style.style.color = mlibs::geom::Color::hex(colour & 0xffffff);
        mlibs::text::Paragraph line{pen->fonts, std::string(text), std::move(style)};
        line.layout(std::numeric_limits<float>::infinity());
        const auto width = static_cast<int>(std::ceil(line.size().width));
        if (width <= 0) return {{}, 0, height};
        mrender::DisplayList list;
        mrender::text::paint(line, list, {0, (static_cast<float>(height) - line.size().height) / 2});
        mrender::raster::Surface into(width, height);
        mrender::CpuRenderer{}.render(list, into, {nullptr, &pen->glyphs});
        Written out{.pixels = {}, .width = width, .height = height};
        out.pixels.reserve(into.pixels().size());
        for (const auto& p : into.pixels()) out.pixels.push_back(std::uint32_t{p.a} << 24 | std::uint32_t{p.r} << 16 | std::uint32_t{p.g} << 8 | std::uint32_t{p.b});
        return out;
    };
}

}  // namespace odesk
