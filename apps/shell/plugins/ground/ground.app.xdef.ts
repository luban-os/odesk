// ground: what lies beneath the windows. A workspace with nothing in it says the time, its name and how to begin; one with
// windows in it is the desktop's plain colour.
import { defineApp } from "omui/define";

export default defineApp({
  name: "ground",
  summary: "An empty workspace: the time, its name, how to begin",
  version: "0.1.0",
  places: { desk: { ground: [{ id: "ground", view: "ui/ground.view.xdef.ts" }] } },
  messages: {
    en: { workspace: "Workspace {$number}", begin: "to open something, or to go to it", keys: "Super Space" },
    "zh-Hans": { workspace: "工作区 {$number}", begin: "打开或前往任何东西", keys: "Super 空格" },
  },
  effects: ["read"],
});
