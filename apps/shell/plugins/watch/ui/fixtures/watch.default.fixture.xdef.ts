import { defineFixture } from "omui/viewdoc";
import { agents, log, rows, state } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 460,
  height: 640,
  signals: { state },
  models: { agents: rows("agent", agents), log: rows("done", log) },
  variants: { dark: { theme: ["neutral_dark", "compact"] }, chinese: { language: "zh-Hans" } },
});
