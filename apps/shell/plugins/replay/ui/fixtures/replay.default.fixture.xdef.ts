import { defineFixture } from "omui/viewdoc";
import { past, rows, state } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 900,
  height: 640,
  signals: { state, then: { index: 212, count: 300, text: "10:05:12", words: "Move the window “report.md” to workspace 2", name: "ada", plays: false } },
  models: { past: rows("then", past) },
  variants: { dark: { theme: ["neutral_dark", "compact"] } },
});
