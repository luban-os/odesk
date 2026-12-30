import { defineFixture } from "omui/viewdoc";
import { rows, state, time, workspaces } from "../../../../tests/data/desk.ts";

const empty = workspaces.map((each) => ({ ...each, current: each.workspace === 4, windows: each.workspace === 4 ? 0 : each.windows }));

export default defineFixture({
  width: 1280,
  height: 800,
  theme: ["neutral", "compact"],
  signals: { state: { ...state, current: 4 }, time },
  models: { workspaces: rows("workspace", empty) },
  variants: { dark: { theme: ["neutral_dark", "compact"] } },
});
