import { defineFixture } from "omui/viewdoc";
import { agents, rows, state, time, workspaces } from "../../../../tests/data/desk.ts";

// A telephone held upright: who works here and the time are said, the middle gives way.
export default defineFixture({
  theme: ["neutral", "compact"],
  width: 411,
  height: 36,
  signals: { state: { ...state, screen: [411, 914] }, time, open: "", room: { start: 132, end: 0 } },
  models: { workspaces: rows("workspace", workspaces), agents: rows("agent", agents) },
  variants: { dark: { theme: ["neutral_dark", "compact"] }, chinese: { language: "zh-Hans" } },
});
