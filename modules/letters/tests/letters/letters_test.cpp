// odesk.letters: a line is as high as it was asked for, of the colour, the same each time, and words of several scripts
// are each other's, not boxes.
import std;
import mcpplibs.mtest;
import odesk.core;
import odesk.letters;

using namespace mcpplibs::mtest;

UTest Letters__ALineOfAnyLanguage{"Letters.ALineOfAnyLanguage", tag{"letters"}, [] {
    const auto writes = odesk::letters();
    std::set<std::vector<std::uint32_t>> seen;
    for (const std::string_view text : {"Notes", "笔记", "ملاحظات", "Заметки", "笔记 — Notes"}) {
        const auto line = writes(text, 14, 0xffe6e9ef);
        expect(line.height == 14 && line.width > 10 && line.pixels.size() == static_cast<std::size_t>(line.width) * 14) << text;
        expect(std::ranges::any_of(line.pixels, [](auto p) { return p >> 24 > 200; })) << text << ": there is ink";
        expect(std::ranges::all_of(line.pixels, [](auto p) { return (p >> 16 & 255) <= (p >> 24) && (p & 255) <= (p >> 24); })) << text << ": colours are multiplied by the opacity";
        expect(seen.insert(line.pixels).second) << text << " is no other's picture";
        expect(writes(text, 14, 0xffe6e9ef).pixels == line.pixels) << text;
    }
    expect(writes("", 14, 0xffffffff).width == 0);
}};
