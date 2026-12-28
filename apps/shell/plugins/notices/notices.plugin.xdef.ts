// notices: what went wrong with something a person asked, at the foot of the screen.
import { definePlugin } from "workbench/define";

export default definePlugin({
  name: "notices",
  summary: "Short notices at the foot of the screen",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "desk@1",
  contributes: { notices: [{ id: "notices", view: "ui/notices.view.xdef.ts" }], messages: { en: { title: "Notices" }, "zh-Hans": { title: "通知" } } },
  effects: ["read"],
});
