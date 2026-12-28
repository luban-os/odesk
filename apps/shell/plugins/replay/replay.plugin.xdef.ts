// replay: the desktop as it was. It shows `then` and `past`, which an agent asks for by `desktop.past`.
import { definePlugin } from "workbench/define";

export default definePlugin({
  name: "replay",
  summary: "The desktop as it was at any of the moments that are kept, looked at one by one or played",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "desk@1",
  contributes: {
    views: [{ id: "replay", view: "ui/replay.view.xdef.ts" }],
    messages: {
      en: { title: "As it was", close: "Close", play: "Play", pause: "Pause", moment: "The moment", nothing: "Nothing is kept yet", hand: "Moved by hand", back: "One moment back", on: "One moment on" },
      "zh-Hans": { title: "过去的样子", close: "关闭", play: "播放", pause: "暂停", moment: "时刻", nothing: "还没有留下什么", hand: "用手移动", back: "退一步", on: "进一步" },
    },
  },
  effects: ["read"],
});
