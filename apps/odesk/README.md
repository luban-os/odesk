# odesk

The desktop as a program: programs come in at a path and show their windows upon one plane, a person and agents act upon it alike.

```sh
odesk                      # a window of the system's; upon a machine without one: odesk --monitors
OPENSAL=local:$XDG_RUNTIME_DIR/odesk/person osal-letter
odesk --rule=stack --at=/tmp/desk --as=agent:dev notes letter.txt
```

| Word | |
|---|---|
| `--monitors` | a screen of the machine's own |
| `--at=PATH` | where programs come in; the file system says who can reach it |
| `--as=ACTOR` | on whose behalf what comes in there acts |
| `--rule=tile\|stack` | how a workspace arranges its windows |

Keys: Super and 1 to 9 a workspace; Super+W the whole plane, and back; Super+F all of the screen; Super+Q asks a window to close; Super and an arrow the window that way; Alt+Tab the next.

The displays beneath are openhal's: the program `openhal-display` is beside this one or on `PATH`, or `OPENHAL_DISPLAY` names another.
