// odesk.client: a desktop that runs, asked from another program: a command line's word, an MCP client's server, the
// desktop's own interface. It knows the desktop's conversation alone, nothing of what is behind it.
//
//     auto desktop = odesk::asked("odesk");
//     (*desktop)->request(R"({"op":"desktop.state"})", reply);
export module odesk.client;

import std;
export import meng.agent;
export import :desktop_catalog;    // what may be asked of it
export import :interface_catalog;  // … by its own interface

export namespace odesk {

// The desktop at an endpoint of this user's own (`odesk`, `odesk.ada`), asked as whom that place says.
std::expected<std::unique_ptr<meng::agent::Session>, std::string> asked(std::string_view name);

}  // namespace odesk
