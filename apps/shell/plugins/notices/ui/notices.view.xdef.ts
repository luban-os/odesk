import { defineView } from "openmui/define";

const at = (name: string) => `notices.${name}`;
const say = (key: string, args = "") => ({ expr: `tr('notices.${key}'${args && `, ${args}`})` });
const button = (id: string, label: unknown, press: object[], name: string) => ({ type: "tool_button", id: at(id), props: { label, shrink: 0 }, on: { activated: press }, children: [{ type: "icon", id: at(`${id}.icon`), props: { name, color: "text_muted", size: 15 } }] });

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
              props: { gap: 10, align: "center", max_width: 520, padding_left: 14, padding_right: 6, padding_y: 6, background: "surface", radius: 10, shadow: "overlay" },
              children: [
                {
                  if: "each.name == ''",
                  then: [{ type: "icon", id: at("each.icon"), props: { name: "alert", color: { expr: "each.tone" }, size: 16 } }],
                  else: [{ type: "avatar", id: at("each.face"), props: { name: { expr: "each.name" }, participant: { expr: "each.participant" }, size: 22 } }],
                },
                {
                  type: "column",
                  id: at("each.words"),
                  props: { shrink: 1, min_width: 0 },
                  children: [
                    { if: "each.name != ''", then: [{ type: "text", id: at("each.who"), props: { text: say("asks", "{'name': each.name}"), style: "caption", color: "text_muted", wrap: false, max_lines: 1 } }] },
                    { type: "text", id: at("each.text"), props: { text: { expr: "each.text" }, style: "caption", color: "text", max_lines: 3 } },
                  ],
                },
                { if: "each.window > 0", then: [{ type: "button", id: at("each.show"), props: { text: say("show"), shrink: 0 }, on: { activated: [{ verb: "desktop.focus", args: { window: "each.window" } }, { verb: "interface.dismiss", args: { id: "each.id" } }] } }] },
                button("each.close", say("close"), [{ verb: "interface.dismiss", args: { id: "each.id" } }], "close"),
              ],
            },
          ],
        },
      ],
    },
  },
});
