# odesk.programs

What can be started upon the desktop, found on this system: a person's applications, and the programs of a folder.

| | |
|---|---|
| applications | installed from one signed file each ([omui.app](https://github.com/meng-engine/omui/tree/main/modules/app)), the version before kept; omui's player shows each in a window |
| programs | the files of a folder that run and show themselves by opensal, by their names |

```cpp
oversight.starts(odesk::programs({.applications = …, .player = …, .folders = {…}}), folder);
```

The desktop's operations are `desktop.programs`, `desktop.start`, `desktop.install`, `desktop.previous` and `desktop.uninstall`. A program that is started has a place of its own to come in at, which says who it is and on whose behalf it runs; what an agent installs or goes back from, a person is asked about first.

A package of its own: the desktop and its agents know no kind of program ([odesk.agent](../agent)'s `Programs`).
