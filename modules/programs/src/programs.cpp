module odesk.programs;

import std;
import mcpplibs.os;
import omui.app;

namespace odesk {

namespace os = mcpplibs::os;
namespace fs = std::filesystem;
using agent::Startable;

namespace {

bool image(const fs::path& file) { return file.extension() == ".oke" || file.extension() == ".okb"; }

class Here final : public agent::Programs {
public:
    explicit Here(ProgramsOptions options) : options_{std::move(options)}, installed_{options_.applications} {}

    std::vector<Startable> all() override {
        std::vector<Startable> out;
        if (!options_.applications.empty())
            for (const auto& one : installed_.all())
                if (one.enabled) out.push_back(said_of(one));
        for (const auto& [name, file] : files())
            if (std::ranges::none_of(out, [&](const Startable& known) { return known.name == name; })) out.push_back({.name = name, .title = name, .summary = {}, .installed = false, .version = {}, .before = {}, .publisher = {}});
        std::ranges::sort(out, {}, &Startable::name);
        return out;
    }
    std::expected<Ended, std::string> start(std::string_view name, const fs::path& place) override {
        os::process::spawn_options how;
        if (const auto one = installed_.find(name); one && one->enabled) {
            if (options_.player.empty()) return std::unexpected(std::format("`{}` is shown by omui's player, which is not here", name));
            how.program = options_.player;
            how.args = {"--manifest", os::fs::utf8(one->directory)};
        } else {
            const auto known = files();
            const auto found = std::ranges::find(known, name, &std::pair<std::string, fs::path>::first);
            if (found == known.end()) return std::unexpected(std::format("no program `{}` is here", name));
            how.program = found->second;
        }
        how.env = {{"OPENSAL", "local:" + os::fs::utf8(place)}};
        how.out = how.err = os::process::stdio::inherit;
        how.bound_lifetime = true;    // a program of a desktop's goes with it
        auto started = os::process::process::spawn(how);
        if (!started) return std::unexpected(std::format("`{}` cannot be started: {}", name, started.error().message()));
        std::erase_if(running_, [](const auto& one) { return ended(*one); });
        const auto held = running_.emplace_back(std::make_shared<os::process::process>(std::move(*started)));
        return [held] { return ended(*held); };
    }
    std::expected<agent::Offered, std::string> offers(const fs::path& file) override {
        const auto bytes = os::fs::read(file);
        if (!bytes) return std::unexpected(std::format("{}: {}", os::fs::utf8(file), bytes.error().message()));
        return omui::app::offered(*bytes).transform([](auto what) { return agent::Offered{.name = std::move(what.name), .version = std::move(what.version), .publisher = std::move(what.publisher), .digest = std::move(what.digest)}; });
    }
    // It runs here before it is placed: one that does not is not installed.
    std::expected<Startable, std::string> install(const fs::path& file, const std::optional<std::string>& publisher, std::string_view digest) override {
        const auto bytes = os::fs::read(file);
        if (!bytes) return std::unexpected(std::format("{}: {}", os::fs::utf8(file), bytes.error().message()));
        if (const auto what = omui::app::offered(*bytes); !digest.empty() && (!what || what->digest != digest)) return std::unexpected(std::format("{} is another file than the one that was asked about", os::fs::utf8(file)));
        return installed_.install(*bytes, {.publisher = publisher, .replace = true, .check = [](const omui::app::Manifest&, const fs::path& directory) { return omui::app::Alone::start(directory).transform([](const auto&) {}); }})
            .transform([this](const auto& one) { return said_of(one); });
    }
    std::expected<Startable, std::string> previous(std::string_view name) override {
        return installed_.back(name).transform([this](const auto& one) { return said_of(one); });
    }
    std::expected<void, std::string> uninstall(std::string_view name) override { return installed_.remove(name); }

private:
    static std::optional<int> ended(os::process::process& one) {
        const auto status = one.try_wait();
        return status && *status ? std::optional((*status)->shell_code()) : std::nullopt;
    }
    Startable said_of(const omui::app::Installed& one) const {
        Startable out{.name = one.name, .title = one.name, .summary = {}, .installed = true, .version = one.version, .before = one.before, .publisher = one.publisher};
        if (const auto file = omui::app::manifest_in(one.directory))
            if (const auto app = omui::app::load_manifest(*file)) out.title = omui::app::title_of(*app, options_.locale), out.summary = app->summary;
        return out;
    }
    // The programs of the folders, by their names; of two called the same the first folder's.
    std::vector<std::pair<std::string, fs::path>> files() const {
        std::vector<std::pair<std::string, fs::path>> out;
        for (const auto& folder : options_.folders) {
            std::error_code failed;
            for (const auto& each : fs::directory_iterator(folder, failed)) {
                std::error_code none;
                const auto      name = os::fs::utf8(each.path().stem());
                constexpr auto  runs = fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
                if (name.empty() || name.starts_with('.') || !each.is_regular_file(none)) continue;
                if (!image(each.path()) && (each.status(none).permissions() & runs) == fs::perms::none) continue;
                if (std::ranges::none_of(out, [&](const auto& known) { return known.first == name; })) out.emplace_back(name, each.path());
            }
        }
        return out;
    }

    ProgramsOptions                                     options_;
    omui::app::Applications                             installed_;
    std::vector<std::shared_ptr<os::process::process>>  running_;    // their ends are taken note of
};

}  // namespace

ProgramsOptions known_here(const fs::path& beside) {
    const auto      player = program_in(beside, "omui-player");
    ProgramsOptions out{.applications = omui::app::own_places().applications, .player = !player.empty() ? player : os::env::find_executable("omui-player").value_or(fs::path{}), .folders = {}, .locale = {}};
    if (const auto data = os::dirs::data()) out.folders.push_back(*data / "odesk" / "programs");
    out.folders.push_back(beside / "programs");
    return out;
}
fs::path program_in(const fs::path& folder, std::string_view name) {
    for (const auto& file : {std::format("{}{}", name, os::conventions().exe_suffix), std::format("{}.oke", name)}) {
        std::error_code none;
        if (auto at = folder / os::fs::from_utf8(file); fs::is_regular_file(at, none)) return at;
    }
    return {};
}
std::shared_ptr<agent::Programs> programs(ProgramsOptions options) { return std::make_shared<Here>(std::move(options)); }

}  // namespace odesk
