// watch: who works at this desktop and what they did. It has no code: it shows `agents` and `log`, which an agent asks for
// by `desktop.state` and `desktop.log`, and presses are the desktop's operations.
import { definePlugin } from "workbench/define";

export default definePlugin({
  name: "watch",
  summary: "Who works at this desktop: each agent with what it did last, and what was done lately by anybody",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "desk@1",
  contributes: {
    views: [{ id: "watch", view: "ui/watch.view.xdef.ts" }],
    messages: {
      en: {
        title: "At work here",
        close: "Close",
        nobody: "No agent works at this desktop",
        nothing: "Nothing was done yet",
        lately: "Lately",
        replay: "Go back in time",
        stopped: "Stopped by you",
        yet: "Has done nothing yet",
        windows: ".match {$count :number}\none {{{$count} window}}\n* {{{$count} windows}}",
        ordinary: "asks before what cannot be undone",
        observer: "only looks",
        admin: "administers",
        owner: "owns this desktop",
        refused: "was not done",
        waits: "asked you first",
        you: "You",
      },
      "zh-Hans": {
        title: "正在这里工作的",
        close: "关闭",
        nobody: "没有 Agent 在这个桌面上工作",
        nothing: "还没有做过什么",
        lately: "最近",
        replay: "回看过去",
        stopped: "已被你停止",
        yet: "还没有做什么",
        windows: "{$count} 个窗口",
        ordinary: "不能撤回的事先问你",
        observer: "只看",
        admin: "管理这个桌面",
        owner: "拥有这个桌面",
        refused: "没有做成",
        waits: "先问了你",
        you: "你",
      },
    },
  },
  effects: ["read"],
});
