// notices: at the foot of the screen, what an agent asks the person to look at, and what went wrong with something they
// asked themselves.
import { defineApp } from "omui/define";

export default defineApp({
  name: "notices",
  summary: "Short notices at the foot of the screen",
  version: "0.1.0",
  places: { desk: { notices: [{ id: "notices", view: "ui/notices.view.xdef.ts" }] } },
  messages: { en: { title: "Notices", show: "Go there", close: "Put away", asks: "{$name} asks you to look" }, "zh-Hans": { title: "通知", show: "去看", close: "收起", asks: "{$name} 请你看" } },
  effects: ["read"],
});
