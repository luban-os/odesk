// odesk: a desktop, and the words by which one that runs is asked.
//
//   odesk                                 a desktop: in a window of the system's, or upon the first screen where it has none
//   odesk --agent=ada                     and an agent works at it, by its own name
//   odesk start notes                     a program it knows, upon the desktop that runs; `odesk programs` says which
//   odesk run ./notes letter.txt          any other, by its file
//   odesk state                           what is on it; every operation of its catalog is a command (`odesk --help`)
//   odesk mcp --as=ada                    the same operations for an MCP client, as this agent
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import odesk.agent;
import odesk.client;
import odesk.core;
import odesk.letters;
import odesk.programs;
import openas;
import nlohmann.json;

namespace os = mcpplibs::os;
using Words = std::span<const std::string_view>;

namespace {

constexpr std::string_view kPerson = "person", kInterface = "interface";

int refuses(std::string_view why, int code = 1) {
    std::println(std::cerr, "odesk: {}", why);
    return code;
}
// Where whoever goes by this name asks, and where their programs come in.
std::string endpoint_of(std::string_view who) { return who == kPerson ? std::string("odesk") : std::format("odesk.{}", who); }

// ── a desktop that runs, asked ──

int asks(Words words, std::string_view who) {
    auto session = odesk::asked(endpoint_of(who));
    if (!session) return refuses(session.error());
    return meng::agent::command_line(**session, words, std::cout, std::cerr, {.product = "desktop", .version = "0.1.0", .about = "A desktop for people and agents: the operations of the one that runs", .program = "odesk"});
}
int speaks_mcp(std::string_view who) {
    auto session = odesk::asked(endpoint_of(who));
    if (!session) return refuses(session.error());
    return meng::agent::serve_mcp(**session, std::cin, std::cout, {.name = "odesk", .version = "0.1.0"});
}
int runs(Words words, std::string_view who) {
    if (words.empty()) return refuses("which program? `odesk run notes letter.txt`", 2);
    auto session = odesk::asked(endpoint_of(who));
    if (!session) return refuses(session.error());
    std::string path;
    for (const auto& line : meng::agent::answer_to(**session, R"({"op":"desktop.state"})").records)
        if (const auto record = nlohmann::json::parse(line, nullptr, false); record.is_object() && record.contains("data"))
            for (const auto& place : record["data"]["places"])
                if (place["name"] == who) path = place["path"];
    if (path.empty()) return refuses("no program comes in at that desktop by this name");
    os::process::spawn_options how;
    how.program = os::fs::from_utf8(words.front());
    for (const auto word : words.subspan(1)) how.args.emplace_back(word);
    how.env.emplace_back("OPENSAL", "local:" + path);
    how.out = how.err = os::process::stdio::inherit;
    auto started = os::process::process::spawn(how);
    if (!started) return refuses(std::format("`{}` cannot be started: {}", words.front(), started.error().message()));
    const auto ended = started->wait();
    return ended ? static_cast<int>(ended->code) : 1;
}

// ── a desktop ──

// The person's language, as the session says it: "zh_CN.UTF-8".
std::string language() {
    for (const auto* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (auto value = os::env::get(name); value && !value->empty()) return *std::move(value);
    return "en";
}

mcpplibs::cmdline::App desktop_words() {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Option;
    return App("odesk")
        .description("A desktop for people and agents: several programs upon one plane. `odesk run PROGRAM` starts one upon it; every operation of `odesk describe desktop` is a command of the one that runs")
        .option(Option("monitors").help("a screen of the machine's own, where no other system shows windows"))
        .option(Option("screens").takes_value().value_name("NUMBER").help("so many windows, each a screen of this desktop, where another system shows windows (1)"))
        .option(Option("agent").takes_value().multiple().value_name("NAME[=LEVEL]").help("an agent that works at this desktop: it asks and its programs come in by this name; how far it goes unasked, where that is not `--level`"))
        .option(Option("admin").takes_value().value_name("NAME").help("the agent that looks after this desktop: all but what is its owner's, and what the others may is its to say"))
        .option(Option("admin-gives").takes_value().multiple().value_name("EFFECT@OPERATION").help("what the admin may let the others without asking its owner, `reversible@desktop.*`; what is not taken back or reaches outside, operation by operation (none: the owner says so as it is asked)"))
        .option(Option("owner").takes_value().value_name("NAME").help("the agent this desktop is of (the person, when none is said)"))
        .option(Option("level").takes_value().value_name("LEVEL").help("what an ordinary agent may do unasked: `observe`, `propose`, `edit` (the default) or `open`"))
        .option(Option("interface").takes_value().value_name("PROGRAM").help("the program that draws the desktop's interface: `odesk-shell` beside this one where it is there"))
        .option(Option("own").takes_value().value_name("DIR").help("where the interface is kept as it is changed here, with its history (this user's data directory when none is said; `none`: it is as it is shipped, and is not changed)"))
        .option(Option("programs").takes_value().multiple().value_name("DIR").help("a folder of programs that can be started here (beside the folder `programs` with this program, and this user's own)"))
        .option(Option("plain").help("no interface: the desktop as it draws itself"))
        .option(Option("rule").takes_value().value_name("RULE").help("how a workspace arranges its windows: `tile` (the default) or `stack`"));
}

// The desktop's interface: a program of its own, started again when it ends. One that ends three times within a minute is
// begun as it is shipped, whatever was changed here; if that ends so too, the desktop goes on as it draws itself.
class Interface {
public:
    Interface(std::filesystem::path program, std::filesystem::path own, std::string shown_at, std::string asks_at) : program_{std::move(program)}, own_{std::move(own)}, shown_at_{std::move(shown_at)}, asks_at_{std::move(asks_at)} {}
    // Called where the desktop turns; when it wants to be called again.
    std::optional<std::chrono::steady_clock::time_point> look() {
        const auto now = std::chrono::steady_clock::now();
        if (running_.valid()) {
            const auto ended = running_.try_wait();
            if (ended && !*ended) return now + std::chrono::seconds{1};
            running_ = {};
            std::erase_if(ends_, [&](auto at) { return now - at > std::chrono::minutes{1}; });
            ends_.push_back(now);
            const bool as_shipped = ends_.size() >= 3 && !own_.empty();
            if (as_shipped) own_.clear(), ends_.clear();
            std::println(std::cerr, "odesk: the interface ended{}", as_shipped ? " three times within a minute: it is started as it is shipped" : ends_.size() < 3 ? "; it is started again" : " three times within a minute: the desktop goes on without one");
        }
        if (ends_.size() >= 3) return std::nullopt;
        os::process::spawn_options how;
        how.program = program_;
        if (!own_.empty()) how.args.push_back("--own=" + os::fs::utf8(own_));
        how.env = {{"OPENSAL", "local:" + shown_at_}, {"ODESK", asks_at_}};
        how.out = how.err = os::process::stdio::inherit;
        how.bound_lifetime = true;
        auto started = os::process::process::spawn(how);
        if (!started) {
            std::println(std::cerr, "odesk: `{}` cannot be started: {}", os::fs::utf8(program_), started.error().message());
            ends_.assign(3, now);
            return std::nullopt;
        }
        running_ = *std::move(started);
        return now + std::chrono::seconds{1};
    }

private:
    std::filesystem::path                              program_, own_;
    std::string                                        shown_at_, asks_at_;
    os::process::process                               running_;
    std::vector<std::chrono::steady_clock::time_point> ends_;
};

// Where the person put the screens beside one another, and which is the first: kept with what else is theirs.
class Screens {
public:
    explicit Screens(std::filesystem::path file) : file_{std::move(file)} {
        std::ifstream in{file_, std::ios::binary};
        const auto    kept = nlohmann::json::parse(in, nullptr, false);
        if (!kept.is_object()) return;
        if (const auto it = kept.find("first"); it != kept.end() && it->is_string()) first = *it;
        if (const auto it = kept.find("at"); it != kept.end() && it->is_object())
            for (auto each = it->begin(); each != it->end(); ++each)
                if (const auto& place = *each; place.is_array() && place.size() == 2 && place[0].is_number() && place[1].is_number())
                    at[each.key()] = {place[0].template get<double>(), place[1].template get<double>()};
    }
    // As they lie now, where there are several.
    void look(const odesk::Desktop& desktop) {
        if (file_.empty() || desktop.version() == version_) return;
        const auto facts = desktop.facts();
        version_ = facts.version;
        if (facts.screens.size() < 2) return;
        auto now = at;
        for (const auto& each : facts.screens) now[each.id] = {each.at.x, each.at.y};
        if (now == at && first == facts.screens.front().id) return;
        at = std::move(now), first = facts.screens.front().id;
        nlohmann::json out{{"first", first}, {"at", nlohmann::json::object()}};
        for (const auto& [id, place] : at) out["at"][id] = {place.x, place.y};
        std::error_code failed;
        std::filesystem::create_directories(file_.parent_path(), failed);
        std::ofstream{file_, std::ios::binary} << out.dump(2) << "\n";
    }
    std::map<std::string, odesk::layout::Point> at;
    std::string                                 first;

private:
    std::filesystem::path file_;
    std::uint64_t         version_ { 0 };
};

int desktop(int count, char** given) {
    const auto parsed = desktop_words().parse(count, given);
    if (!parsed) return parsed.error().is_error() ? refuses(parsed.error().message, 2) : 0;
    const auto& said = *parsed;

    odesk::Desktop::Options options;
    options.writes = odesk::letters();
    const auto locale = language();
    options.phrases = odesk::agent::phrases_in(locale);
    if (const auto rule = said.value("rule")) {
        const auto known = openwx::rule_named(*rule);
        if (!known) return refuses(std::format("there is no rule `{}`: `tile` or `stack`", *rule), 2);
        options.layout.rule = *known;
    }
    const auto data = os::dirs::data();
    Screens    screens{data ? *data / "odesk" / "screens.json" : std::filesystem::path{}};
    options.screens_at = screens.at, options.first_screen = screens.first;
    if (const auto many = said.value("screens")) {
        std::uint32_t number = 0;
        if (const auto read = std::from_chars(many->data(), many->data() + many->size(), number); read.ec != std::errc{} || number < 1 || number > 8) return refuses("`--screens` is 1 to 8 windows", 2);
        options.screens = number;
    }
    const auto level = meng::agent::control::parse_level(said.value("level").value_or("edit"));
    if (!level) return refuses("a level is `observe`, `propose`, `edit` or `open`", 2);
    const auto here = os::dirs::runtime();
    if (!here) return refuses("this system says no place for what a session keeps while it runs");
    const auto folder = *here / "odesk";
    // What programs come in at is the person's alone. An ok image cannot say so of a directory: there it is as private as the
    // place this system keeps for the person's session.
    std::error_code failed;
    if (std::filesystem::create_directories(folder, failed)) std::filesystem::permissions(folder, std::filesystem::perms::owner_all, failed);
    if (failed && failed != std::errc::function_not_supported) return refuses(std::format("{} cannot be kept to this person: {}", os::fs::utf8(folder), failed.message()));

    auto made = odesk::Desktop::upon(osal::provided(said.is_flag_set("monitors") ? std::vector<std::string>{"--monitors"} : std::vector<std::string>{}), std::move(options));
    if (!made) return refuses(made.error());
    auto& desktop = **made;

    // The person, and each agent: a place its programs come in at, and one it asks at.
    odesk::agent::Oversight oversight{desktop, *level, locale};
    odesk::agent::Oversight::Terms terms;
    for (const auto& given : said.option_or_empty("admin-gives").values) {
        const auto kind = odesk::agent::Oversight::kind_of(given);
        if (!kind) return refuses(std::format("`{}`: a kind of grants is an effect and operations: `reversible@desktop.*`", given), 2);
        terms.gives.push_back(*kind);
    }
    oversight.terms(std::move(terms));
    std::vector<std::unique_ptr<odesk::agent::Served>> served;
    using odesk::agent::Position;
    struct Comes {
        std::string                                name;
        Position                                   position;
        std::optional<meng::agent::control::Level> level;
    };
    std::vector<Comes> names{{std::string(kPerson), Position::owner, {}}};
    for (const auto& [option, position] : {std::pair{"owner", Position::owner}, {"admin", Position::admin}, {"agent", Position::none}})
        for (const auto& given : said.option_or_empty(option).values) {
            const auto cut = given.find('=');
            const auto each = given.substr(0, cut);
            const auto level = cut == given.npos ? std::nullopt : meng::agent::control::parse_level(std::string_view(given).substr(cut + 1));
            if (cut != given.npos && (!level || position != Position::none)) return refuses(std::format("`{}`: an agent's level is `observe`, `propose`, `edit` or `open`", given), 2);
            if (each.empty() || each == kPerson || each == kInterface || each.contains(':') || each.contains('/')) return refuses(std::format("`{}` is no agent's name", each), 2);
            if (std::ranges::none_of(names, [&](const auto& known) { return known.name == each; })) names.emplace_back(each, position, level);
        }
    for (const auto& [name, position, level] : names) {
        const bool person = name == kPerson;
        const openas::Actor actor{person ? openas::Kind::person : openas::Kind::agent, person ? std::string() : name, {}};
        if (const auto listens = desktop.listen(folder / os::fs::from_utf8(name), {.name = name, .actor = person ? std::string() : "agent:" + name, .confined = {}, .position = person ? std::string() : std::string(odesk::agent::name_of(position))}); !listens) return refuses(listens.error());
        served.push_back(std::make_unique<odesk::agent::Served>(oversight, endpoint_of(name), actor, position, false, level));
        if (const auto started = served.back()->start(); !started) return refuses(started.error());
        std::cout << std::format("{}: OPENSAL=local:{}, endpoint {}", name, os::fs::utf8(folder / os::fs::from_utf8(name)), endpoint_of(name)) << std::endl;
    }
    // What can be started: a person's applications, which omui's player shows, and the programs of these folders.
    const auto own_folder = std::filesystem::absolute(os::fs::from_utf8(given[0]), failed).parent_path();
    auto       known = odesk::known_here(own_folder);
    known.locale = locale;
    for (const auto& folder : said.option_or_empty("programs").values | std::views::reverse) known.folders.insert(known.folders.begin(), std::filesystem::absolute(os::fs::from_utf8(folder), failed));
    oversight.starts(odesk::programs(std::move(known)), folder);
    // Its interface comes in at a place of its own, and what it asks is what the person does.
    std::unique_ptr<Interface> interface;
    if (!said.is_flag_set("plain")) {
        const auto program = said.value("interface") ? os::fs::from_utf8(*said.value("interface")) : odesk::program_in(own_folder, "odesk-shell");
        if (!program.empty()) {
            const auto at = folder / kInterface;
            const auto endpoint = endpoint_of(kInterface);
            if (const auto listens = desktop.listen(at, {.name = std::string(kInterface), .actor = {}, .confined = {}, .shell = true}); !listens) return refuses(listens.error());
            served.push_back(std::make_unique<odesk::agent::Served>(oversight, endpoint, openas::Actor{openas::Kind::person, {}, {}}, Position::none, true));
            if (const auto started = served.back()->start(); !started) return refuses(started.error());
            std::filesystem::path own;
            if (const auto given = said.value("own")) own = *given == "none" ? std::filesystem::path{} : std::filesystem::absolute(os::fs::from_utf8(*given), failed);
            else if (data) own = *data / "odesk" / "interface";
            interface = std::make_unique<Interface>(program, std::move(own), os::fs::utf8(at), endpoint);
        }
    }
    for (auto next = std::optional{std::chrono::steady_clock::now()};;) {
        const auto most = next ? std::max(std::chrono::nanoseconds{0}, std::chrono::nanoseconds{*next - std::chrono::steady_clock::now()}) : std::chrono::nanoseconds{std::chrono::hours{1}};
        if (!desktop.turn(most)) return 0;
        next = interface ? interface->look() : std::nullopt;
        for (const auto& each : served) {
            each->pump();
            if (const auto due = each->next(); due && (!next || *due < *next)) next = due;
        }
        if (const auto due = oversight.look(); due && (!next || *due < *next)) next = due;
        screens.look(desktop);
    }
}

}  // namespace

int main(int count, char** given) {
    std::vector<std::string_view> words(given + 1, given + count);
    // A word that is no option asks a desktop that runs.
    if (words.empty() || (words.front().starts_with("-") && !words.front().starts_with("--as="))) return desktop(count, given);
    // Who asks is said before what is asked (`--as=ada stand 2 maximized`), and after `mcp`; after an operation it is a parameter.
    std::string who(kPerson);
    const auto  named = [&](std::size_t at) {
        if (at >= words.size() || !words[at].starts_with("--as=")) return;
        who = words[at].substr(5);
        words.erase(words.begin() + static_cast<std::ptrdiff_t>(at));
    };
    named(0);
    if (!words.empty() && words.front() == "mcp") named(1);
    if (words.empty()) return refuses("`--as` says who asks: what?", 2);
    if (words.front() == "mcp") return speaks_mcp(who);
    if (words.front() == "run") return runs(std::span(words).subspan(1), who);
    return asks(words, who);
}
