// The interface as the program it is (`odesk-shell`), shown by a desktop upon displays nobody sees: an agent that asks the
// desktop reaches it, changes what the person sees while it runs, is held where the person is asked first, and has the way
// back. Its own copy is changed, and what it was started from never is.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import nlohmann.json;
import odesk.agent;
import odesk.core;
import openas;
import osal.headless;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

namespace {

fs::path plugins() { return fs::absolute(fs::is_directory("plugins") ? "plugins" : "apps/shell/plugins"); }

struct Runs {
    fs::path                             own = temp_dir() / "interface", place = temp_dir() / "in";
    osal::Headless                       person;
    std::unique_ptr<odesk::Desktop>      desktop;
    std::optional<odesk::agent::Oversight> oversight;
    std::unique_ptr<odesk::agent::Served> served;
    std::unique_ptr<odesk::agent::DesktopSubject> subject;
    std::unique_ptr<meng::agent::SubjectSession>  ada;
    std::jthread                         turns;
    os::process::process                 shell;

    explicit Runs(const fs::path& program) {
        auto made = odesk::Desktop::upon(person.stage(), {});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        desktop = *std::move(made);
        oversight.emplace(*desktop);
        const auto listens = desktop->listen(place, {.name = "interface", .actor = {}, .confined = {}, .shell = true});
        expect(fatal(listens.has_value())) << (listens ? "" : listens.error());
        const auto name = std::format("odesk-test-{:08x}", std::random_device{}());
        served = std::make_unique<odesk::agent::Served>(*oversight, name, openas::Actor{openas::Kind::person, {}, {}}, odesk::agent::Position::none, true);
        const auto started = served->start();
        expect(fatal(started.has_value())) << (started ? "" : started.error());
        subject = std::make_unique<odesk::agent::DesktopSubject>(*desktop, &*oversight);
        const openas::Actor actor{openas::Kind::agent, "ada", {}};
        const auto&         books = oversight->books();
        ada = std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{subject.get()},
                                                            meng::agent::SessionOptions{.access = oversight->admits(actor, odesk::agent::Position::none), .actor = actor, .facts = books.facts, .changes = books.changes, .approvals = books.approvals});
        turns = std::jthread([this](std::stop_token ends) {
            while (!ends.stop_requested() && desktop->turn(20ms)) served->pump(), (void)oversight->look();
        });
        os::process::spawn_options how;
        how.program = program;
        how.args = {"--plugins=" + os::fs::utf8(plugins()), "--own=" + os::fs::utf8(own)};
        how.env = {{"OPENSAL", "local:" + os::fs::utf8(place)}, {"ODESK", name}};
        how.out = how.err = os::process::stdio::inherit;
        how.bound_lifetime = true;
        auto runs = os::process::process::spawn(how);
        expect(fatal(runs.has_value()));
        shell = *std::move(runs);
    }
    ~Runs() {
        turns.request_stop();
        if (turns.joinable()) turns.join();
        if (shell.valid()) (void)shell.kill(), (void)shell.wait();
    }
    // The interface asked as an agent asks it: through the desktop. Its answer's data, its exit code as `exit`.
    Json asks(Json says) {
        Json out = Json::object();
        const auto answered = meng::agent::answer_to(*ada, Json{{"op", "desktop.request"}, {"says", std::move(says)}}.dump(), 20s);
        out["exit"] = answered.exit_code;
        for (const auto& line : answered.records) {
            const auto record = Json::parse(line);
            if (record["kind"] == "error") out["code"] = record["code"], out["text"] = record["text"];
            if (record["kind"] != "data") continue;
            if (record["data"].contains("pending")) out["pending"] = record["data"]["pending"];
            for (const auto& each : record["data"].value("answers", Json::array())) {
                if (each["kind"] == "data" && !out.contains("data")) out["data"] = each["data"];
                if (each["kind"] == "error") out["code"] = each["code"], out["text"] = each["text"], out["exit"] = 1;
            }
        }
        return out;
    }
    bool sooner(auto&& holds) const {
        for (const auto until = std::chrono::steady_clock::now() + 30s; std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(50ms))
            if (holds()) return true;
        return false;
    }
    // What a person sees at a point, as 0xRRGGBB.
    std::uint32_t sees(double x, double y) {
        const auto picture = desktop->picture(odesk::layout::Rect{x, y, 1, 1});
        return picture.pixels.empty() ? 0 : picture.pixels.front() & 0xffffff;
    }
};

}  // namespace

static UTest cases{"odesk-shell", [] {
    "an agent finds the interface through the desktop, changes it as it runs, and takes that back; the bar is asked about first"_test = [] {
        const auto program = os::env::get("MCPP_BIN_ODESK_SHELL");
        expect(fatal(program && !program->empty())) << "the program this package builds";
        Runs runs{os::fs::from_utf8(*program)};
        expect(fatal(runs.sooner([&] { return runs.asks({{"op", "plugin.sources"}})["exit"] == 0; }))) << runs.asks({{"op", "plugin.sources"}}).dump();
        const auto was = runs.sees(5, 500);
        const auto edited = runs.asks({{"op", "plugin.edit"}, {"path", "ground/ui/ground.view.xdef.ts"}, {"find", R"(pointer_events: "none" },)"}, {"put", R"(pointer_events: "none", background: "#204030" },)"}, {"why", "a calm ground"}});
        expect(fatal(edited["exit"] == 0)) << edited.dump();
        expect(runs.sooner([&] { return runs.sees(5, 500) == 0x204030; })) << std::format("{:06x}", runs.sees(5, 500));
        expect(os::fs::read(plugins() / "ground" / "ui" / "ground.view.xdef.ts").value_or("").find("#204030") == std::string::npos) << "what is shipped is as it was";
        // What would not be shown is refused, and nothing is other.
        expect(runs.asks({{"op", "plugin.edit"}, {"path", "ground/ui/ground.view.xdef.ts"}, {"find", "time.text"}, {"put", "nothing.text"}})["exit"] != 0 && runs.sees(5, 500) == 0x204030);
        // The strip everything is found by: a person is asked, and nothing is done until they answer.
        const auto bar = runs.asks({{"op", "plugin.edit"}, {"path", "bar/bar.app.xdef.ts"}, {"find", "Nothing is open"}, {"put", "Nothing here"}});
        expect(bar.contains("pending") && bar["exit"] != 0) << bar.dump();
        expect(os::fs::read(runs.own / "bar" / "bar.app.xdef.ts").value_or("").contains("Nothing is open"));
        const auto back = runs.asks(edited["data"]["undo"]);
        expect(back["exit"] == 0 && runs.sooner([&] { return runs.sees(5, 500) == was; })) << back.dump();
    };
}};
