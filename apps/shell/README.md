# odesk-shell

A desktop's interface: a program like any other, started by `odesk`, that draws a layer beneath the windows and one above them. Everything on it is a plugin's.

```sh
odesk                       # starts the odesk-shell beside it
odesk --plain               # the desktop as it draws itself
odesk-shell --plugins=DIR   # other plugins (a directory of them)
odesk-shell --own=DIR       # this person's own set, changed while it runs
```

| Plugin ([`plugins/`](plugins)) | Place | |
|---|---|---|
| `bar` | `bar` | Workspaces, what is in front, who works here, the time. A window that fills the screen has all of it: the strip is away until a view is opened |
| `find` | `find` | One field for windows, programs and everything the desktop can do |
| `watch` | `views` | Each agent and what it did last; what was done lately |
| `replay` | `views` | The desktop as it was, one moment after another |
| `notices` | `notices` | What an agent asks the person to look at, outlined where it is; what went wrong with something asked |
| `ground` | `ground` | An empty workspace: the time, its name, how to begin |
| `pointer` | `pointer` | The person's pointer: each of its shapes and how one becomes another, pressed, busy, and larger where it is looked for |

- **What a person sees an agent can ask.** A view is given the desktop's facts and lists and does its operations, by name, and nothing else ([`src/layers.cppm`](src/layers.cppm) lists them).
- **It holds no facts.** Started again, it reads them and goes on. It has no file and no network but what the desktop gives it.
- **Windows go their way**: where one is put elsewhere, the interface says with each frame where it is drawn; the core composes its picture there, and points and presses go by what is seen.
- **The pointer is a view, and waits for none**: it is drawn here at the density of each screen ([`src/pointer.cppm`](src/pointer.cppm)) and given to the desktop as pictures, which the displays move. One that nobody could point with — too small, without light and dark, pointing beside itself — is refused as it is designed, and says why. What follows it (`pointer_effects`) is a layer over everything.
- **Agents are seen at work**: an act on record is shown as it is done, by [workbench](https://github.com/meng-engine/workbench)'s pointer at the window it is about.
- **A plugin that is wrong stands alone**: its place is empty, a notice says why, the others go on.

Each plugin is an application whose places are the desktop's (`places.desk`), written in TypeScript; `mstudio open --dir apps/shell` opens them in Meng Studio. Each view's states are in `ui/fixtures`, all over the sample in [`tests/data/desk.ts`](tests/data/desk.ts).

Tests (`mcpp test`): the interface over a stand-in desktop, without a screen; the plugin suite every program's plugins are held to.
