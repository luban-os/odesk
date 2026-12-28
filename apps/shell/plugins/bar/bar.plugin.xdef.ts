// bar: the strip over the desktop. At its start the workspaces, in its middle what is typed to, at its end who works here
// and the time. It has no code: what it shows are the desktop's facts, what its items do are the desktop's operations.
import { definePlugin } from "workbench/define";

export default definePlugin({
  name: "bar",
  summary: "The strip over the desktop: workspaces, what is in front, who works here, the time",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "desk@1",
  contributes: {
    bar: "ui/bar.view.xdef.ts",
    messages: {
      en: {
        workspace: "Workspace {$number}, {$windows} windows",
        everything: "Everything on the plane",
        back: "Back to the workspace",
        find: "Find a window, a program, something to do",
        nothing: "Nothing is open",
        agents: "At work here",
        keys: "Super Space",
        more: "More",
      },
      "zh-Hans": {
        workspace: "工作区 {$number}，{$windows} 个窗口",
        everything: "平面上的一切",
        back: "回到工作区",
        find: "查找窗口、程序或要做的事",
        nothing: "没有打开的窗口",
        agents: "正在这里工作的",
        keys: "Super 空格",
        more: "更多",
      },
    },
  },
  effects: ["read"],
});
