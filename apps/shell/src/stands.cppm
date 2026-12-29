// odesk.shell:stands — how the desktop stands, as a text kept in each version of its interface beside the plugins' files: light or
// dark, the workspaces by their names and rules, and where each program's windows are. Going to a version asks the desktop for
// what differs; a program that does not run now is not started, and a window no version speaks of stays where it is.
export module odesk.shell:stands;

import std;
import omui.core;

export namespace odesk::shell {

inline constexpr std::string_view kStands = "stands.json";    // among a version's files

// Of the facts (`desktop.state`): the same standing, the same text.
std::string stands_of(const omui::Value& state);
// What is asked of the desktop, a request a line, to have it stand so.
std::expected<std::vector<std::string>, std::string> requests_for(std::string_view stands, const omui::Value& state);

}  // namespace odesk::shell
