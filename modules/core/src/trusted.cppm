// odesk.trusted: what the desktop says to its person itself, over everything there is: who waits for an answer, and that
// all agents can be stopped. It is drawn here and nowhere else, so nobody else can write it, cover it or press it.
//
//   the strip   at the screen's top left, as high as the interface's own: stop, or go on; how many wait
//   the card    beneath it, while somebody waits: who asks, what for, why it is asked; no and yes
//
// It is a picture and the places upon it that are pressed; what a press means, its owner is told.
export module odesk.trusted;

import std;
import odesk.core;

export namespace odesk::trusted {

struct Place {
    std::int32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
    bool has(std::int32_t at_x, std::int32_t at_y) const { return at_x >= x && at_y >= y && at_x < x + width && at_y < y + height; }
};
struct Button { Place at; Said means; };
// Upon its own picture, from its top left; the picture lies at `at` of the screen. Device pixels.
struct Panel {
    Place                      at;
    std::vector<std::uint32_t> pixels;                // blue, green, red, opacity, multiplied
    std::vector<Button>        buttons;
};
struct Look {
    bool            dark { false };                   // its colours are its own: the interface chooses the light or the dark ones
    const Phrases&  phrases;
    const Writes&   writes;
    double          scale { 1 };
    double          strip { 30 };                     // how high it is, logical pixels
};

// Empty where there is nothing to say: no agent works here and nobody waits.
Panel strip(const Trusted& says, const Look& look);
// Of the first who waits; empty where nobody does.
Panel card(const Trusted& says, const Look& look);

}  // namespace odesk::trusted

module :private;

namespace odesk::trusted {

namespace {

struct Colours { std::uint32_t paper, ink, quiet, edge, accent, on_accent, warns, good; };
constexpr Colours kLight{0xffffffff, 0xff1b1d22, 0xff5c626e, 0xffd9dbe0, 0xff2563eb, 0xffffffff, 0xffc2410c, 0xff15803d};
constexpr Colours kDark{0xff23262d, 0xffeceef2, 0xffa9afbc, 0xff434957, 0xff3b82f6, 0xffffffff, 0xfff97316, 0xff22c55e};

// A colour with so much of itself, over what is there.
std::uint32_t part_of(std::uint32_t colour, double much) {
    const auto part = [&](int shift) { return static_cast<std::uint32_t>(std::lround((colour >> shift & 255) * much)) << shift; };
    return part(24) | part(16) | part(8) | part(0);
}
std::uint32_t over(std::uint32_t pixel, std::uint32_t beneath) {
    const auto left = 255 - (pixel >> 24);
    const auto part = [&](int shift) { return std::min(255u, (pixel >> shift & 255) + ((beneath >> shift & 255) * left + 127) / 255) << shift; };
    return part(24) | part(16) | part(8) | part(0);
}

struct Sheet {
    std::int32_t               width, height;
    std::vector<std::uint32_t> pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

    // A place with round corners, each pixel by how much of it lies within.
    void fill(const Place& at, double round, std::uint32_t colour) {
        const double half_x = at.width / 2.0, half_y = at.height / 2.0;
        round = std::min({round, half_x, half_y});
        for (auto y = std::max(0, at.y); y < std::min(height, at.y + at.height); ++y)
            for (auto x = std::max(0, at.x); x < std::min(width, at.x + at.width); ++x) {
                const double from_x = std::abs(x + 0.5 - at.x - half_x) - (half_x - round), from_y = std::abs(y + 0.5 - at.y - half_y) - (half_y - round);
                const double out = std::hypot(std::max(from_x, 0.0), std::max(from_y, 0.0)) + std::min(std::max(from_x, from_y), 0.0) - round;
                put(x, y, part_of(colour, std::clamp(0.5 - out, 0.0, 1.0)));
            }
    }
    void write(const Written& what, std::int32_t left, std::int32_t top) {
        for (auto y = std::max(0, -top); y < std::min(what.height, height - top); ++y)
            for (auto x = std::max(0, -left); x < std::min(what.width, width - left); ++x) put(left + x, top + y, what.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(what.width) + static_cast<std::size_t>(x)]);
    }

private:
    void put(std::int32_t x, std::int32_t y, std::uint32_t pixel) {
        auto& to = pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
        to = over(pixel, to);
    }
};

struct Measure {
    const Look& look;
    std::int32_t operator()(double logical) const { return static_cast<std::int32_t>(std::lround(logical * look.scale)); }
};

// Said whole, in as many lines as it takes: a person who answers has read all of it. A word wider than a line is cut
// between its letters, and no line begins with a sign that ends what is before it. Whoever asks sees to it that it is no longer than one reads; what is all the same is cut at `kMostLines`,
// and never made.
constexpr std::size_t kMostLines = 48;
constexpr std::array<std::string_view, 12> kEnds{"，", "。", "、", "；", "：", "！", "？", "」", "』", "）", "”", "…"};
std::vector<Written> lines(std::string_view text, std::int32_t across, std::int32_t high, std::uint32_t colour, const Writes& writes) {
    std::vector<std::string> said;
    std::string              line;
    const auto fits = [&](const std::string& of) { return writes(of, high, colour).width <= across; };
    const auto ends = [&] { said.push_back(std::exchange(line, {})); };
    for (std::size_t at = 0; at < text.size() && said.size() < kMostLines;) {
        if (text[at] == '\n') { ends(), ++at; continue; }
        // What is not parted: letters and digits of one word, or a single sign of any other writing.
        auto end = at + 1;
        while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
        if (static_cast<unsigned char>(text[at]) < 0x80 && text[at] != ' ')
            while (end < text.size() && static_cast<unsigned char>(text[end]) < 0x80 && text[end] != ' ' && text[end] != '\n') ++end;
        for (bool more = true; more;) {
            const auto ends_it = std::ranges::find_if(kEnds, [&](std::string_view sign) { return text.substr(end).starts_with(sign); });
            more = ends_it != kEnds.end();
            if (more) end += ends_it->size();
        }
        std::string piece(text.substr(at, end - at));
        at = end;
        if (fits(line + piece)) { line += piece; continue; }
        if (!line.empty()) ends();
        if (piece == " ") continue;
        while (!fits(piece) && said.size() < kMostLines) {
            auto cut = piece.size() - 1;
            while (cut > 1 && !fits(piece.substr(0, cut))) --cut;
            said.push_back(piece.substr(0, cut)), piece.erase(0, cut);
        }
        line = piece;
    }
    if (!line.empty()) ends();
    std::vector<Written> out;
    for (const auto& each : said) out.push_back(writes(each, high, colour));
    return out;
}

}  // namespace

Panel strip(const Trusted& says, const Look& look) {
    if (says.agents == 0 && says.questions.empty()) return {};
    const Measure of{look};
    const auto&   colours = look.dark ? kDark : kLight;
    const auto    high = of(look.strip), letters = of(12), inset = of(10), mark = of(8), gap = of(6);
    const auto    word = look.writes(says.stopped ? look.phrases.goes_on : look.phrases.stops, letters, colours.ink);
    const auto    count = says.questions.empty() ? Written{} : look.writes(std::format("{}", says.questions.size()), letters, colours.paper);
    // The place of the count is kept when nothing waits: the strip is as wide as before when a question comes, and does not
    // cover what the interface has beside it.
    const auto    pill = std::max(count.width + of(10), of(18));
    const auto    note = says.note.empty() ? Written{} : look.writes(says.note, letters, colours.quiet);
    const auto    noted = note.width ? gap * 2 + note.width : 0;
    const auto    wide = inset + mark + gap + word.width + noted + gap * 2 + pill + inset;
    Sheet         sheet{wide, high};
    sheet.fill({0, 0, wide, high}, 0, colours.paper);
    // A square stops, a ring that is open goes on; told apart by their words too.
    const Place sign{inset, (high - mark) / 2, mark, mark};
    says.stopped ? sheet.fill(sign, mark / 2.0, colours.good) : sheet.fill(sign, look.scale * 1.5, colours.warns);
    sheet.write(word, inset + mark + gap, (high - word.height) / 2);
    if (noted) sheet.write(note, inset + mark + gap + word.width + gap * 2, (high - note.height) / 2);
    if (!says.questions.empty()) {
        const Place at{wide - inset - pill, (high - of(18)) / 2, pill, of(18)};
        sheet.fill(at, at.height / 2.0, colours.warns);
        sheet.write(count, at.x + (pill - count.width) / 2, (high - count.height) / 2);
    }
    const auto pressed = inset + mark + gap + word.width + gap;
    return {{0, 0, wide, high}, std::move(sheet.pixels), {{{0, 0, pressed, high}, {.what = says.stopped ? Said::What::go_on : Said::What::stop}}}};
}

Panel card(const Trusted& says, const Look& look) {
    if (says.questions.empty()) return {};
    const Measure of{look};
    const auto&   colours = look.dark ? kDark : kLight;
    const auto&   asks = says.questions.front();
    const auto    wide = of(380), inset = of(16), letters = of(13), small = of(12), across = wide - 2 * inset, high = of(30);
    const auto    who = lines(std::vformat(look.phrases.asks, std::make_format_args(asks.who)), across, small, colours.quiet, look.writes);
    const auto    what = lines(asks.what, across, letters, colours.ink, look.writes);
    const auto    why = lines(asks.why, across, small, colours.quiet, look.writes);
    const auto    tall_of = [&](const std::vector<Written>& all) { return std::ranges::fold_left(all, 0, [&](std::int32_t sum, const Written& line) { return sum + line.height + of(4); }); };
    // Its answers, the last at the right and the one that does it; where they are wider than the card, one beneath another.
    std::vector<std::string> choices = asks.choices.empty() ? std::vector{look.phrases.no, look.phrases.yes} : asks.choices;
    const auto    ink = [&](std::size_t n) { return asks.choices.empty() && n == 1 ? colours.on_accent : colours.ink; };
    std::vector<Written>      words;
    std::vector<std::int32_t> rooms;
    for (std::size_t n = 0; n < choices.size(); ++n) {
        auto drawn = lines(choices[n], across - of(28), letters, ink(n), look.writes);
        words.push_back(drawn.empty() ? Written{} : std::move(drawn.front())), rooms.push_back(std::max(words.back().width + of(28), of(76)));
    }
    const bool    beneath = std::ranges::fold_left(rooms, 0, std::plus{}) + of(8) * static_cast<std::int32_t>(rooms.size() - 1) > across;
    const auto    answers = beneath ? static_cast<std::int32_t>(choices.size()) * (high + of(6)) - of(6) : high;
    const auto    tall = inset + tall_of(who) + of(6) + tall_of(what) + of(6) + tall_of(why) + of(12) + answers + inset;
    Sheet         sheet{wide, tall};
    sheet.fill({0, 0, wide, tall}, of(10), colours.edge);
    sheet.fill({1, 1, wide - 2, tall - 2}, of(10) - 1, colours.paper);
    auto y = inset;
    for (const auto* const each : {&who, &what, &why}) {
        for (const auto& line : *each) sheet.write(line, inset, y), y += line.height + of(4);
        y += of(6);
    }
    y = tall - inset - answers;
    Panel out{{of(8), of(look.strip + 8), wide, tall}, {}, {}};
    auto  right = wide - inset;
    for (auto n = choices.size(); n-- > 0;) {
        const Place at = beneath ? Place{inset, y + static_cast<std::int32_t>(n) * (high + of(6)), across, high} : Place{right - rooms[n], y, rooms[n], high};
        const bool  does = asks.choices.empty() && n == 1;
        sheet.fill(at, of(6), does ? colours.accent : colours.edge);
        if (!does) sheet.fill({at.x + 1, at.y + 1, at.width - 2, at.height - 2}, of(6) - 1, colours.paper);
        sheet.write(words[n], at.x + (at.width - words[n].width) / 2, at.y + (high - words[n].height) / 2);
        out.buttons.push_back({at, {.what = Said::What::answer, .question = asks.number, .choice = n}});
        right -= rooms[n] + of(8);
    }
    out.pixels = std::move(sheet.pixels);
    return out;
}

}  // namespace odesk::trusted
