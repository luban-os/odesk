# odesk.core

The desktop without a face: several programs upon one plane. Each program is served by osal's rules (`osal.server`), to which the desktop is one more provider of displays; where windows lie is decided by [`xdesk.layout`](../layout).

```cpp
import odesk.core;

auto desktop = odesk::Desktop::upon(osal::provided(), {.title = "odesk"});
(*desktop)->admit(connection, {.name = "notes", .actor = "agent:dev"});
while ((*desktop)->turn(std::chrono::seconds{1})) {}
```

| Module | |
|---|---|
| `odesk.core` | `Desktop`: programs admitted and dismissed; focus, keys, pointer and touch; what agents do by a hand of their own (`act`); the facts of the desktop with a version; the operations a person and an agent have alike |
| `odesk.participant` | An act of such a hand as its moments, at the pace of a hand |
| `odesk.trusted` | What the desktop says to its person itself: that every agent can be stopped, who waits for an answer |
| `odesk.picture` | The plain picture: colours and pictures put together, drawn again only where something changed |

- **Beneath**: a display asked for, where the system has windows (the desktop is then a window, or several: `Options::screens`), or every one there is. Each is a screen of the desktop at its own density and pace.
- **Who works here** has a pointer, a keyboard and a clipboard each: the person, and every agent that acts. A program knows one pointer, so acts in it follow one another, and the person comes before all.
- **A program is not trusted**: its pictures are read into memory of the desktop's own; one that shortens its file, or says what does not fit, ends itself and nobody else.
- **Facts are whole without a picture**: `facts()` names every program, workspace, window, dialog and menu, with its place; `version()` changes whenever they do.
- **Threads**: a program is served on a thread of its own; every call may come from any thread; `turn` takes what has come from beneath and draws.
- **Its interface is a program too** (`Run::shell`): it draws a layer beneath the windows and one above, and says where windows are drawn while they move (`present`). The windows' pictures are composed here, so a slow interface delays no program, and one that ends leaves the plain picture.
- **Its own word** (`trusted`, `said`): drawn here, over everything, in colours no interface gives; a press counts where the person's own device made it, and half a second after a question came.
- **Not here**: letters beyond small Latin ones (`Options::writes` gives them), who may do what. They are the program's that shows the desktop.

Tests (`mcpp test`): opensal's conformance suite against the desktop, at several densities, what lies between several programs, two agents and a person in three windows a thousand times each, and two screens.
