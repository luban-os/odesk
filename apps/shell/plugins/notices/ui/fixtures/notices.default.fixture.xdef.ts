import { defineFixture } from "omui/viewdoc";

export default defineFixture({ width: 720, height: 220, theme: ["neutral", "compact"], models: { notices: [{ key: "notice-1", text: "The window “report.md” stays: its program says it has unsaved work", tone: "danger" }] }, variants: { dark: { theme: ["neutral_dark", "compact"] } } });
