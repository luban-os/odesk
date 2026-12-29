import { defineFixture } from "omui/viewdoc";
import { rows, state, time, workspaces } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 1280,
  height: 36,
  signals: { state, time, open: "", room: { start: 0, end: 0 } },
  models: { workspaces: rows("workspace", workspaces.slice(0, 1)), agents: [] },
});
