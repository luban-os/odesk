import { defineFixture } from "omui/viewdoc";
import { state } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 460,
  height: 640,
  signals: { state: { ...state, stopped: true } },
  models: { agents: [], log: [] },
});
