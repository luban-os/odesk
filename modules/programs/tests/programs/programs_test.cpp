// What can be started upon the desktop (odesk.programs): the programs of a folder and a person's applications, by their names;
// an application installed from its file, the next version over it, gone back to and taken away; one that does not run is not
// installed; a program that is started comes in where it is told to.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.crypto;
import odesk.programs;
import omui.app;

using namespace mcpplibs::mtest;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

namespace {

fs::path fresh(std::string_view name) {
    const auto      to = temp_dir() / name;
    std::error_code failed;
    fs::remove_all(to, failed);
    fs::create_directories(to);
    return to;
}
void put(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    expect(fatal(os::fs::write_atomic(file, text).has_value())) << file.string();
}
// An application of one view, as its file.
fs::path packed(const fs::path& root, std::string_view version, std::string_view code = "import { operation } from 'omui/app';\noperation('notes.read', () => ({}));\n") {
    const auto at = root / std::format("notes-{}", version);
    put(at / "notes.app.xdef.json", std::format(R"({{"$format":"app@1","app":{{"name":"notes","version":"{}","summary":"Notes, found as you type","effects":["read"],"entry":"main.js","catalogs":["notes.ops.xdef.ts"],"places":{{"windows":[{{"id":"notes","view":"notes.view.xdef.json"}}]}},"messages":{{"en":{{"title":"Notes"}},"zh-Hans":{{"title":"便笺"}}}}}}}})", version));
    put(at / "main.js", code);
    put(at / "notes.ops.xdef.ts", R"(import { defineOps } from "mlibs/define";
export default defineOps({ product: "notes", module: "notes", namespace: "notes", doc: "Notes.",
  operations: [{ name: "notes.read", effect: "read", summary: "What is noted", params: [], result: "json", examples: [{ op: "notes.read" }] }] });
)");
    put(at / "notes.view.xdef.json", R"({"$format":"view@1","omui":"0.1","view":{"name":"notes","root":{"type":"text","id":"notes","props":{"text":"Notes"}}}})");
    std::array<std::uint8_t, 32> seed{};
    seed.fill(7);
    const auto made = omui::app::pack(at, *mlibs::crypto::SigningKey::from_seed(seed));
    expect(fatal(made.has_value())) << (made ? "" : made.error());
    const auto file = root / std::format("notes-{}.bundle", version);
    expect(fatal(os::fs::write(file, made->bytes).has_value()));
    return file;
}

}  // namespace

static UTest cases{"odesk.programs", [] {
    "an application installed from its file, its title in the person's language; the next version, the one before again, taken away"_test = [] {
        const auto root = fresh("installed");
        const auto known = odesk::programs({.applications = root / "applications", .player = {}, .folders = {}, .locale = "zh_CN.UTF-8"});
        expect(known->all().empty());
        const auto offered = known->offers(packed(root, "0.1.0"));
        expect(offered && offered->name == "notes" && offered->version == "0.1.0" && offered->publisher.size() == 64u && !known->offers(root / "nothing")) << (offered ? "" : offered.error());
        expect(!known->install(packed(root, "0.1.0"), {}, "another's digest") && known->all().empty()) << "not the one that was asked about";
        const auto placed = known->install(packed(root, "0.1.0"), {}, offered->digest);
        expect(fatal(placed.has_value())) << (placed ? "" : placed.error());
        const auto all = known->all();
        expect(fatal(all.size() == 1u));
        expect(all[0].name == "notes" && all[0].title == "便笺" && all[0].summary == "Notes, found as you type" && all[0].installed && all[0].version == "0.1.0") << all[0].title;
        const auto next = known->install(packed(root, "0.2.0"), {}, {});
        expect(next && next->version == "0.2.0" && next->before == "0.1.0") << (next ? "" : next.error());
        const auto was = known->previous("notes");
        expect(was && was->version == "0.1.0") << (was ? "" : was.error());
        const auto broken = known->install(packed(root, "0.3.0", "throw new Error('no');\n"), {}, {});
        expect(!broken && known->all()[0].version == "0.1.0") << "one that does not run is not installed";
        expect(!known->start("notes", root / "place").has_value()) << "without omui's player nobody shows it, which is said";
        expect(known->uninstall("notes").has_value() && known->all().empty() && !known->uninstall("notes"));
    };

    "a program beside another: this system's, or the ok image"_test = [] {
        const auto root = fresh("beside");
        expect(odesk::program_in(root, "odesk-shell").empty());
        put(root / "odesk-shell.oke", "an image");
        expect(odesk::program_in(root, "odesk-shell") == root / "odesk-shell.oke");
        const auto own = std::format("odesk-shell{}", os::conventions().exe_suffix);
        put(root / own, "a program");
        expect(odesk::program_in(root, "odesk-shell") == root / own);
    };

    "the programs of a folder, by their names; one is started with where it comes in"_test = [] {
        if constexpr (os::is_windows) return;    // what runs is told by its ending there
        const auto root = fresh("folder");
        put(root / "programs" / "says", std::format("#!/bin/sh\nprintf '%s %s' \"$OPENSAL\" \"$#\" > '{}'\nexit 3\n", (root / "said").string()));
        put(root / "programs" / "readme.txt", "no program");
        put(root / "programs" / "drawn.oke", "an image, which its loader reads");
        // An ok image has no word for who may run a file; the rest is a system's.
        std::error_code none;
        fs::permissions(root / "programs" / "says", fs::perms::owner_all, none);
        const auto known = odesk::programs({.applications = {}, .player = {}, .folders = {root / "programs", root / "nowhere"}, .locale = {}});
        const auto all = known->all();
        expect(!all.empty() && all[0].name == "drawn" && !all[0].installed) << all.size();
        if (none) return;
        expect(fatal(all.size() == 2u && all[1].name == "says" && !all[1].installed)) << all.size();
        const auto ended = known->start("says", root / "place");
        expect(fatal(ended.has_value())) << (ended ? "" : ended.error());
        std::optional<int> code;
        for (int look = 0; look < 500 && !code; ++look) {
            code = (*ended)();
            if (!code) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expect(code == 3) << code.value_or(-1);
        expect(os::fs::read(root / "said").value_or("") == std::format("local:{} 0", (root / "place").string())) << os::fs::read(root / "said").value_or("");
        const auto nobody = known->start("nobody", root / "place");
        expect(!nobody && nobody.error().contains("nobody"));
    };
}};
