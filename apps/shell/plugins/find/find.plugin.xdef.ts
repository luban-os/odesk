// find: one field for everything: a window by its name, a program's, and all the desktop can do, asked for its arguments
// where it has some. Super and the space bar open it, as the field in the bar does.
import { definePlugin } from "workbench/define";

export default definePlugin({
  name: "find",
  summary: "One field for windows, programs and everything the desktop can do",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "desk@1",
  contributes: {
    find: [{ id: "find", view: "ui/find.view.xdef.ts" }],
    messages: {
      en: { label: "Find", placeholder: "A window, or what to do" },
      "zh-Hans": { label: "查找", placeholder: "一个窗口，或要做的事" },
    },
  },
  effects: ["read"],
});
