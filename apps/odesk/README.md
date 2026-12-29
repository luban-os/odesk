# odesk

The desktop as a program, and the words by which one that runs is asked. Programs come in at a path and show their windows upon one plane; a person and agents act upon it alike.

```sh
odesk --agent=ada          # a window of the system's; upon a machine without one: --monitors
odesk programs             # what can be started; `odesk start notes` starts one
odesk run ./notes          # any other, by its file
odesk state                # what is on it, as JSON: every operation of the catalog is a command
odesk --as=ada focus 2     # asked by an agent, by its own name
odesk mcp --as=ada         # the same operations for an MCP client
odesk approvals            # what agents wait to be allowed; `odesk approve 1 yes` answers it
```

| Word of a desktop | |
|---|---|
| `--monitors` | a screen of the machine's own |
| `--agent=NAME[=LEVEL]` | an agent works at it: a place its programs come in at (`OPENSAL=local:…`), and one it asks at; its own level where it is not `--level` |
| `--admin=NAME`, `--owner=NAME` | the agent that looks after it; the agent it is of, in the person's place |
| `--own=DIR` | where the interface is kept as it is changed here (`none`: as it is shipped) |
| `--level=…` | what agents may do unasked: `observe`, `propose`, `edit` (the default: what can be taken back), `open` |
| `--programs=DIR` | a folder of programs that can be started, beside `programs` with this program and this user's own |
| `--interface=PROGRAM`, `--plain` | what draws the interface (`odesk-shell` beside this program), or nothing does |
| `--rule=tile\|stack` | how a workspace arranges its windows |

Keys: Super and 1 to 9 a workspace; Super+W the whole plane, and back; Super+F all of the screen; Super+Q asks a window to close; Super and an arrow the window that way; Alt+Tab the next.

A finger: along a title, the next window, where they do not all fit; kept upon it first, it picks the window up; upon the plane, it moves the plane. Within a window it is the program's.

The displays beneath are openhal's: the program `openhal-display` is beside this one or on `PATH`, or `OPENHAL_DISPLAY` names another. An application a person installed is shown by omui's player, `omui-player` beside this program or on `PATH`. What runs on the desktop's behalf is in the session's own directory (`$XDG_RUNTIME_DIR/odesk`), which is this user's alone.
