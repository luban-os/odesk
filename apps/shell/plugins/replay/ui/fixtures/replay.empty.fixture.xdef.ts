import { defineFixture } from "omui/viewdoc";
import { state } from "../../../../tests/data/desk.ts";

export default defineFixture({
  theme: ["neutral", "compact"],
  width: 900,
  height: 640,
  signals: { state, then: { index: 0, count: 0, text: "", words: "", name: "", plays: false } },
  models: { past: [] },
});
