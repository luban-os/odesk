// odesk-shell: the interface of the desktop that started it. OPENSAL says where its two windows are shown, ODESK where the
// desktop is asked.
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.i18n;
import mlibs.i18n.cldr;
import mlibs.text.harfbuzz;
import omui.core;
import omui.host.desktop;
import omui.host.opensal;
import omui.view;
import odesk.shell;

namespace os = mcpplibs::os;

namespace {

int refuses(std::string_view why, int code = 1) {
    std::println(std::cerr, "odesk-shell: {}", why);
    return code;
}

}  // namespace

int main(int count, char** given) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Option;
    const auto parsed = App("odesk-shell")
                            .description("The interface of a desktop, started by `odesk`: plugins beneath the windows and above them")
                            .option(Option("own").takes_value().value_name("DIR").help("where this person's own set of plugins is kept, changed as the desktop runs; it begins as the first directory of `--plugins` is"))
                            .option(Option("asked-first").takes_value().multiple().value_name("PLUGIN").help("a plugin an agent changes only once the person agreed (`bar`, `find` and `notices` when none is said)"))
                            .option(Option("plugins").takes_value().multiple().value_name("DIR").help("a directory of plugins (`plugins` beside this program when none is said)"))
                            .parse(count, given);
    if (!parsed) return parsed.error().is_error() ? refuses(parsed.error().message, 2) : 0;
    const auto endpoint = os::env::get("ODESK");
    if (!endpoint || !os::env::get("OPENSAL")) return refuses("it is started by `odesk`, which says where it is shown and whom it asks");

    odesk::shell::Options options;
    for (const auto& each : parsed->option_or_empty("plugins").values) options.plugins.push_back(os::fs::from_utf8(each));
    if (const auto own = parsed->value("own")) options.own = os::fs::from_utf8(*own);
    // What the person finds their windows by, and learns by what is going on.
    std::vector<std::string> asked_first;
    for (const auto& each : parsed->option_or_empty("asked-first").values) asked_first.push_back(std::format("plugin/{}", each));
    if (asked_first.empty()) asked_first = {"plugin/bar", "plugin/find", "plugin/notices"};
    if (options.plugins.empty()) {
        std::error_code failed;
        const auto beside = std::filesystem::absolute(os::fs::from_utf8(given[0]), failed).parent_path() / "plugins";
        if (std::filesystem::is_directory(beside, failed)) options.plugins.push_back(beside);
    }

    if (const auto writes = mlibs::text::harfbuzz::install(); !writes) return refuses(writes.error().message);
    omui::host::opensal::install();
    omui::agent::install();                                                    // what of it an agent asks, through the desktop (`desktop.request`)
    // The person's languages, as the system has them, and each one's own rules.
    omui::languages().edit([](mlibs::i18n::Library& library) { mlibs::i18n::cldr::add_to(library); });
    omui::languages().request(omui::system_locales());
    using omui::DesktopOptions;
    // Neither has a frame, and what is not drawn on is seen through.
    omui::Desktop host{{.title = "ground", .size = {1280, 800}, .app = "odesk-shell", .agent_listens = false, .agent_asks_at = std::move(asked_first), .accessibility = false, .background = omui::Color::transparent(), .renderer = DesktopOptions::Renderer::cpu, .frame = DesktopOptions::Frame::framework}};
    if (const auto opened = host.open(); !opened) return refuses(opened.error().text());
    auto over = host.open_window({.name = "over", .title = "over", .size = {1280, 800}});
    if (!over) return refuses(over.error().text());

    odesk::shell::Interface interface{host.runtime(), (*over)->runtime(), std::move(options)};
    for (const auto& what : interface.troubles()) std::println(std::cerr, "odesk-shell: {}", what);
    int  code = 0;
    // What the desktop says is taken in a frame of the upper layer: where windows go is told by that layer's clock, which
    // stands between its frames.
    auto desk = odesk::shell::desk_at(*endpoint, {.run = [&host, queue = &(*over)->runtime().queue()](std::function<void()> what) { queue->post(std::move(what)), host.wake(); },
                                                  .told = [&](odesk::shell::Facts facts) { interface.told(std::move(facts)); },
                                                  .pointer = [&](odesk::shell::PointerNow pointer) { interface.told(pointer); },
                                                  .gone = [&](std::string why) { std::println(std::cerr, "odesk-shell: {}", why), host.quit(code = 1); }});
    if (!desk) return refuses(desk.error());
    interface.meets(**desk);
    (void)host.run();
    return code;
}
