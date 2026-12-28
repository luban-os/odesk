// odesk: several programs upon one plane.
//
//   odesk                                     a window of the system's, or the first screen where it has none
//   odesk --at=/run/user/1000/odesk/notes     programs come in there: OPENSAL=local:/run/user/1000/odesk/notes notes
//   odesk notes letter.txt                    and one is started
//
// It ends when a person closes it, or the display it shows upon is gone.
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import odesk.core;

namespace os = mcpplibs::os;

namespace {

mcpplibs::cmdline::App words() {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Arg, mcpplibs::cmdline::Option;
    return App("odesk")
        .description("A desktop for people and agents: several programs upon one plane")
        .option(Option("monitors").help("a screen of the machine's own, where no other system shows windows"))
        .option(Option("at").takes_value().value_name("PATH").help("where programs come in (OPENSAL=local:PATH); without it, `odesk/person` among what this session keeps while it runs"))
        .option(Option("as").takes_value().value_name("ACTOR").help("on whose behalf what comes in there acts, as openas writes one; without it, the person's"))
        .option(Option("rule").takes_value().value_name("RULE").help("how a workspace arranges its windows: `tile` (the default) or `stack`"))
        .arg(Arg("program").trailing().help("a program to be started upon it, and its arguments"));
}

int refuses(std::string_view why) {
    std::println(std::cerr, "odesk: {}", why);
    return 1;
}

}  // namespace

int main(int count, char** given) {
    const auto parsed = words().parse(count, given);
    if (!parsed) return parsed.error().is_error() ? refuses(parsed.error().message) : 0;
    const auto& said = *parsed;

    odesk::Desktop::Options options;
    if (const auto rule = said.value("rule")) {
        const auto known = openwx::rule_named(*rule);
        if (!known) return refuses(std::format("there is no rule `{}`: `tile` or `stack`", *rule));
        options.layout.rule = *known;
    }
    std::filesystem::path at;
    if (const auto path = said.value("at")) at = os::fs::from_utf8(*path);
    else if (const auto here = os::dirs::runtime()) at = *here / "odesk" / "person";
    else return refuses("this system says no place for what a session keeps while it runs: --at=PATH");
    std::error_code failed;
    if (std::filesystem::create_directories(at.parent_path(), failed)) std::filesystem::permissions(at.parent_path(), std::filesystem::perms::owner_all, failed);

    auto made = odesk::Desktop::upon(osal::provided(said.is_flag_set("monitors") ? std::vector<std::string>{"--monitors"} : std::vector<std::string>{}), std::move(options));
    if (!made) return refuses(made.error());
    auto& desktop = **made;
    odesk::Run run{.name = {}, .actor = said.value("as").value_or(""), .confined = {}};
    if (const auto listens = desktop.listen(at, run); !listens) return refuses(listens.error());
    std::cout << std::format("programs come in with OPENSAL=local:{}", os::fs::utf8(at)) << std::endl;

    std::optional<os::process::process> program;
    if (const auto name = said.positional_or(0, ""); !name.empty()) {
        os::process::spawn_options how;
        how.program = os::fs::from_utf8(name);
        for (std::size_t i = 1; i < said.positional_count(); ++i) how.args.emplace_back(said.positional(i));
        how.env.emplace_back("OPENSAL", std::format("local:{}", os::fs::utf8(at)));
        how.out = how.err = os::process::stdio::inherit;
        auto started = os::process::process::spawn(how);
        if (!started) return refuses(std::format("`{}` cannot be started: {}", name, started.error().message()));
        program = *std::move(started);
    }
    while (desktop.turn(std::chrono::hours{1})) {}
    return 0;
}
