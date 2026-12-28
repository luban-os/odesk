# odesk.agent

The desktop as an agent finds it: one subject of [magent](https://github.com/meng-engine/magent)'s, with a catalog of thirteen operations ([desktop.ops.md](src/catalog/desktop.ops.md)). An agent that knows nothing of it begins with `subjects` and `describe`.

```json
{"op":"desktop.find","words":"notes"}
{"op":"desktop.focus","window":{"$last":"/windows/0/window"}}
```

- **Facts first**: `desktop.state` is whole without a picture; its `version` answers "what is other since then" in a line.
- **Decided before it runs** (openas): what is read or taken back is done; what is not taken back, or reaches further (`desktop.close`, `desktop.input`), is asked about. `access(level)` sets another level.
- **Taken back**: the answer of each change gives the request that undoes it.
- **A window's inside is its program's**: `desktop.input` is a person's hand, for programs that have no operations of their own.

The catalog is declared in [desktop.ops.xdef.ts](desktop.ops.xdef.ts); the tables beside it are generated.

Tests (`mcpp test`): a desktop with two programs, operated by requests alone.
