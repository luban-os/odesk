# odesk

The desktop as a program, and the words by which one that runs is asked. Programs come in at a path and show their windows upon one plane; a person and agents act upon it alike.

```sh
odesk --agent=ada          # a window of the system's; upon a machine without one: --monitors
odesk run notes            # a program upon it
odesk state                # what is on it, as JSON: every operation of the catalog is a command
odesk --as=ada focus 2     # asked by an agent, by its own name
odesk mcp --as=ada         # the same operations for an MCP client
```

| Word of a desktop | |
|---|---|
| `--monitors` | a screen of the machine's own |
| `--agent=NAME[:ROLE]` | an agent works at it: a place its programs come in at (`OPENSAL=local:…`), and one it asks at; `ordinary`, `observer`, `admin` or `owner` |
| `--level=…` | what agents may do unasked: `observe`, `propose`, `edit` (the default: what can be taken back), `open` |
| `--interface=PROGRAM`, `--plain` | what draws the interface (`odesk-shell` beside this program), or nothing does |
| `--rule=tile\|stack` | how a workspace arranges its windows |

Keys: Super and 1 to 9 a workspace; Super+W the whole plane, and back; Super+F all of the screen; Super+Q asks a window to close; Super and an arrow the window that way; Alt+Tab the next.

The displays beneath are openhal's: the program `openhal-display` is beside this one or on `PATH`, or `OPENHAL_DISPLAY` names another. What runs on the desktop's behalf is in the session's own directory (`$XDG_RUNTIME_DIR/odesk`), which is this user's alone.
