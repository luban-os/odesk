// odesk: a desktop, and the words by which one that runs is asked.
//
//   odesk                                 a desktop: in a window of the system's, or upon the first screen where it has none
//   odesk --agent=ada                     and an agent works at it, by its own name
//   odesk run notes letter.txt            a program upon the desktop that runs
//   odesk state                           what is on it; every operation of its catalog is a command (`odesk --help`)
//   odesk mcp --as=ada                    the same operations for an MCP client, as this agent
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import odesk.agent;
import odesk.client;
import odesk.core;
import odesk.letters;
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
std::string value_of(Words words, std::string_view option, std::string_view otherwise = {}) {
    for (const auto word : words)
        if (word.starts_with(option)) return std::string(word.substr(option.size()));
    return std::string(otherwise);
}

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
        .option(Option("agent").takes_value().multiple().value_name("NAME[:ROLE]").help("an agent that works at this desktop: it asks and its programs come in by this name; its role is `ordinary`, `observer`, `admin` or `owner`"))
        .option(Option("level").takes_value().value_name("LEVEL").help("what an ordinary agent may do unasked: `observe`, `propose`, `edit` (the default) or `open`"))
        .option(Option("interface").takes_value().value_name("PROGRAM").help("the program that draws the desktop's interface: `odesk-shell` beside this one where it is there"))
        .option(Option("plain").help("no interface: the desktop as it draws itself"))
        .option(Option("rule").takes_value().value_name("RULE").help("how a workspace arranges its windows: `tile` (the default) or `stack`"));
}

// The desktop's interface: a program of its own, started again when it ends. One that ends three times within a minute is
// left, and the desktop goes on as it draws itself.
class Interface {
public:
    Interface(std::filesystem::path program, std::string shown_at, std::string asks_at) : program_{std::move(program)}, shown_at_{std::move(shown_at)}, asks_at_{std::move(asks_at)} {}
    // Called where the desktop turns; when it wants to be called again.
    std::optional<std::chrono::steady_clock::time_point> look() {
        const auto now = std::chrono::steady_clock::now();
        if (running_.valid()) {
            const auto ended = running_.try_wait();
            if (ended && !*ended) return now + std::chrono::seconds{1};
            running_ = {};
            std::erase_if(ends_, [&](auto at) { return now - at > std::chrono::minutes{1}; });
            ends_.push_back(now);
            std::println(std::cerr, "odesk: the interface ended{}", ends_.size() < 3 ? "; it is started again" : " three times within a minute: the desktop goes on without one");
        }
        if (ends_.size() >= 3) return std::nullopt;
        os::process::spawn_options how;
        how.program = program_;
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
    std::filesystem::path                              program_;
    std::string                                        shown_at_, asks_at_;
    os::process::process                               running_;
    std::vector<std::chrono::steady_clock::time_point> ends_;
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
    const auto level = meng::agent::control::parse_level(said.value("level").value_or("edit"));
    if (!level) return refuses("a level is `observe`, `propose`, `edit` or `open`", 2);
    const auto here = os::dirs::runtime();
    if (!here) return refuses("this system says no place for what a session keeps while it runs");
    const auto folder = *here / "odesk";
    std::error_code failed;
    if (std::filesystem::create_directories(folder, failed)) std::filesystem::permissions(folder, std::filesystem::perms::owner_all, failed);

    auto made = odesk::Desktop::upon(osal::provided(said.is_flag_set("monitors") ? std::vector<std::string>{"--monitors"} : std::vector<std::string>{}), std::move(options));
    if (!made) return refuses(made.error());
    auto& desktop = **made;

    // The person, and each agent: a place its programs come in at, and one it asks at.
    odesk::agent::Oversight oversight{desktop, *level, locale};
    std::vector<std::unique_ptr<odesk::agent::Served>> served;
    std::vector<std::pair<std::string, odesk::agent::Role>> names{{std::string(kPerson), {}}};
    for (const auto& each : said.option_or_empty("agent").values) {
        const auto cut = each.find(':');
        const auto role = cut == each.npos ? std::optional{odesk::agent::Role::ordinary} : odesk::agent::role_named(std::string_view(each).substr(cut + 1));
        if (!role) return refuses(std::format("`{}`: a role is `ordinary`, `observer`, `admin` or `owner`", each), 2);
        names.emplace_back(each.substr(0, cut), *role);
    }
    for (const auto& [name, role] : names) {
        const bool person = name == kPerson;
        const openas::Actor actor{person ? openas::Kind::person : openas::Kind::agent, person ? std::string() : name, {}};
        if (const auto listens = desktop.listen(folder / os::fs::from_utf8(name), {.name = name, .actor = person ? std::string() : "agent:" + name, .confined = {}, .role = person ? std::string() : std::string(odesk::agent::name_of(role))}); !listens) return refuses(listens.error());
        served.push_back(std::make_unique<odesk::agent::Served>(oversight, endpoint_of(name), actor, role));
        if (const auto started = served.back()->start(); !started) return refuses(started.error());
        std::cout << std::format("{}: OPENSAL=local:{}, endpoint {}", name, os::fs::utf8(folder / os::fs::from_utf8(name)), endpoint_of(name)) << std::endl;
    }
    // Its interface comes in at a place of its own, and what it asks is what the person does.
    std::unique_ptr<Interface> interface;
    if (!said.is_flag_set("plain")) {
        const auto beside = std::filesystem::absolute(os::fs::from_utf8(given[0]), failed).parent_path() / (os::is_windows ? "odesk-shell.exe" : "odesk-shell");
        const auto program = said.value("interface") ? os::fs::from_utf8(*said.value("interface")) : std::filesystem::is_regular_file(beside, failed) ? beside : std::filesystem::path{};
        if (!program.empty()) {
            const auto at = folder / kInterface;
            const auto endpoint = endpoint_of(kInterface);
            if (const auto listens = desktop.listen(at, {.name = std::string(kInterface), .actor = {}, .confined = {}, .shell = true}); !listens) return refuses(listens.error());
            served.push_back(std::make_unique<odesk::agent::Served>(oversight, endpoint, openas::Actor{openas::Kind::person, {}, {}}, odesk::agent::Role::ordinary, true));
            if (const auto started = served.back()->start(); !started) return refuses(started.error());
            interface = std::make_unique<Interface>(program, os::fs::utf8(at), endpoint);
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
    }
}

}  // namespace

int main(int count, char** given) {
    std::vector<std::string_view> words(given + 1, given + count);
    // A word that is no option asks a desktop that runs.
    if (words.empty() || (words.front().starts_with("-") && !words.front().starts_with("--as="))) return desktop(count, given);
    const std::string who = value_of(words, "--as=", kPerson);
    if (words.front().starts_with("--as=")) words.erase(words.begin());
    else std::erase_if(words, [first = words.front()](std::string_view word) { return first == "mcp" && word.starts_with("--as="); });
    if (words.empty()) return refuses("`--as` says who asks: what?", 2);
    if (words.front() == "mcp") return speaks_mcp(who);
    if (words.front() == "run") return runs(std::span(words).subspan(1), who);
    return asks(words, who);
}
