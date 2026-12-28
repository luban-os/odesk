import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "notices",
    models: { notices: { type: "notice" } },
    root: {
      type: "column",
      id: "notices.page",
      props: { width: "100%", height: "100%", align: "center", justify: "end", gap: 8, padding: 20, pointer_events: "children" },
      children: [
        {
          for: "each",
          in: "notices",
          body: [
            {
              type: "row",
              props: { gap: 10, align: "center", max_width: 520, padding_x: 14, padding_y: 9, background: "surface", radius: 10, shadow: "overlay" },
              children: [
                { type: "icon", id: "notices.each.icon", props: { name: "alert", color: { expr: "each.tone" }, size: 16 } },
                { type: "text", id: "notices.each.text", props: { text: { expr: "each.text" }, style: "caption", color: "text", max_lines: 3 } },
              ],
            },
          ],
        },
      ],
    },
  },
});
