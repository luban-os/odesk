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
      en: { label: "Find", placeholder: "A window, or what to do", remark: "Tell the agents something about “{$window}”", "remark.desktop": "Tell the agents something", "remark.text": "what they are to know" },
      "zh-Hans": { label: "查找", placeholder: "一个窗口，或要做的事", remark: "就「{$window}」给 Agent 留言", "remark.desktop": "给 Agent 留言", "remark.text": "要让它们知道的事" },
    },
  },
  effects: ["read"],
});
