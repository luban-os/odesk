# odesk

A desktop for people and agents. Several programs share one plane, and everything on it can be found, operated and explained
without a picture. It knows its displays through openhal and its programs' windows through opensal, so it runs in a window of
Linux, macOS or Windows and upon a machine's own screen. C++23 modules. [How it is made](docs/design.md) · [中文](docs/design.zh.md)

The desktop (experimental):

| Package | What |
|---|---|
| [`apps/odesk`](apps/odesk) | The program: the desktop, and the words by which one that runs is asked |
| [`apps/shell`](apps/shell) | Its interface: plugins in TypeScript, changed as it runs |
| [`modules/core`](modules/core) | Windows of several programs upon one plane, their pictures put together, what there is as facts |
| [`modules/agent`](modules/agent) | The desktop as a subject: its operations, who may do what, the person asked and shown |
| [`modules/programs`](modules/programs) | What can be started: a person's applications, and the programs of a folder |
| [`modules/client`](modules/client), [`modules/letters`](modules/letters) | The catalogs whoever asks goes by; the desktop's own writing |
| [`modules/layout`](modules/layout), [`modules/openwx`](modules/openwx) | Tiling and its columns; the window model |

**The compositor upon wlroots** (Linux), until bridges for X11 and Wayland take its place, is still called xdesk: `apps/xdesk`, `modules/base`,
`modules/compositor`, `modules/window`, `modules/opensal-wlr`; and `modules/cursor` (pointers from vector shapes),
`modules/tray` (a status-area icon on Linux, Windows and macOS).

What it shares with Luban OS comes from [base](https://github.com/luban-os/base) (`opensal`,
`openbus`, `luban.xbus`, `luban.telemetry`, `luban.i18n`, `luban.testkit`).

## Build and test

```bash
xlings install              # mcpp, mtest and okrun, as .xlings.json pins them
mcpp build -p odesk.program -p odesk.shell   # the desktop and its interface
mcpp build -p odesk.program -p odesk.shell --target x86_64-openkal   # one file of each for every system: `okrun odesk.oke`
mcpp build -p xdesk-app     # the compositor (Linux)
mtest run --set full        # tests/unit
tools/xdesk_release.sh      # the release archive from a dist build
```

## License

Apache-2.0.
