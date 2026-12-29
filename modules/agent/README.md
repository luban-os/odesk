# odesk.agent

The desktop as an agent finds it: one subject of [magent](https://github.com/meng-engine/magent)'s, with a catalog of its operations ([desktop.ops.md](../client/src/catalog/desktop.ops.md)). An agent that knows nothing of it begins with `subjects` and `describe`.

```json
{"op":"desktop.find","words":"notes"}
{"op":"desktop.focus","window":{"$last":"/windows/0/window"}}
```

- **Facts first**: `desktop.state` is whole without a picture; its `version` answers "what is other since then" in a line.
- **Decided before it runs** (openas): what is read or taken back is done; what is not taken back, or reaches further (`desktop.close`, `desktop.input`), is asked about. `access(level)` sets another level.
- **Taken back**: the answer of each change gives the request that undoes it.
- **Who may what** (`Oversight`): every agent up to its level and what it was granted; the admin and the owner say so while the desktop runs, and answer what the others are asked about.
- **The person** answers questions and stops every agent at the core's own word (`desktop.ask`, `desktop.stop`); who reads what they point at (`desktop.pointed`) gives a reason, and it is on record.
- **The person is shown, not taken there** (`desktop.look_at`): a window or a part of it is outlined with the reason, and they go there by themselves; what they say to that is a remark at the window (`annotate`), and `remarks` of the state is another then.
- **What was**: `desktop.log` says what was done in words a person reads, `desktop.past` how the desktop was then.
- **A window's inside is its program's**: `desktop.input` is a person's hand, for programs that have no operations of their own.

The catalogs are odesk.client's ([desktop.ops.xdef.ts](../client/desktop.ops.xdef.ts)): whoever asks goes by them.

Tests (`mcpp test`): a desktop with two programs, operated by requests alone, and [opendesk](https://github.com/openlifa/opendesk)'s suite, which it passes whole.
