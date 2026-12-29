// odesk.programs: what can be started upon the desktop, found on this system.
//
//   applications   those a person installed (omui.app: one signed file each, the version before kept); omui's player shows each
//   programs       the files of a folder that run and show themselves by opensal, by their names: what a system ships,
//                  Meng Studio among them, and what a person puts there. An ok image runs whatever its file is allowed: its
//                  loader reads it
//
//     auto known = odesk::known_here(own_folder);
//     oversight.starts(odesk::programs(std::move(known)), folder);
export module odesk.programs;

import std;
export import odesk.agent;

export namespace odesk {

struct ProgramsOptions {
    std::filesystem::path              applications;  // where a person's are installed (empty: they have none)
    std::filesystem::path              player;        // omui's, which gives an application its window (empty: none can be started)
    std::vector<std::filesystem::path> folders;       // of programs; one that is not there holds none
    std::string                        locale;        // the person's language, "zh_CN"
};
// What this person has: their applications, omui's player beside this program or else on the path, and the folders `programs` of
// their own and beside this program.
ProgramsOptions                  known_here(const std::filesystem::path& beside);
// The program of that name in a folder: this system's, or the ok image; none where neither is there.
std::filesystem::path            program_in(const std::filesystem::path& folder, std::string_view name);
std::shared_ptr<agent::Programs> programs(ProgramsOptions options);

}  // namespace odesk
