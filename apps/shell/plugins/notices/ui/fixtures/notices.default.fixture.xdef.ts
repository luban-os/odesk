import { defineFixture } from "omui/viewdoc";

const notice = (id: string, text: string, more = {}) => ({ key: id, id, text, tone: "danger", name: "", participant: 0, window: 0, number: 0, ...more });

export default defineFixture({
  width: 720,
  height: 220,
  theme: ["neutral", "compact"],
  models: {
    notices: [
      notice("look-at-4", "Two dates in the second paragraph do not agree", { tone: "text", name: "ada", window: 3, number: 4 }),
      notice("notice-1", "The window “report.md” stays: its program says it has unsaved work"),
    ],
  },
  variants: { dark: { theme: ["neutral_dark", "compact"] } },
});
