import { defineFixture } from "omui/viewdoc";
import { agents, rows, state, time, workspaces } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 1280,
  height: 36,
  signals: { state, time, open: "", room: { start: 132, end: 0 } },
  models: { workspaces: rows("workspace", workspaces), agents: rows("agent", agents) },
  variants: { dark: { theme: ["neutral_dark", "compact"] }, narrow: { width: 720 }, chinese: { language: "zh-Hans" } },
});
