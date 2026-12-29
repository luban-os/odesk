# odesk.client

A desktop that runs, asked from another program: a command line's word, an MCP client's server, the desktop's own interface.

```cpp
import odesk.client;

auto desktop = odesk::asked("odesk");                       // or `odesk.ada`: who asks is who that place says
(*desktop)->request(R"({"op":"desktop.state"})", reply);    // odesk.agent's operations
```

It knows the conversation alone (lines of [magent](https://github.com/meng-engine/magent)'s protocol at a local endpoint) and nothing of what is behind it. A desktop that goes while it is asked answers that request with an error.
