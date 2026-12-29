import { defineView } from "openmui/define";

const at = (name: string) => `ground.${name}`;
const say = (key: string, args = "") => ({ expr: `tr('ground.${key}'${args && `, ${args}`})` });
const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", color: "text_muted", wrap: false, max_lines: 1, ...props } });

export default defineView({
  omui: "0.1",
  view: {
    name: "ground",
    signals: { state: { type: "map", provided: true }, time: { type: "map", provided: true } },
    models: { workspaces: { type: "workspace" } },
    root: {
      type: "column",
      id: "ground.page",
      props: { width: "100%", height: "100%", align: "center", justify: "center", pointer_events: "none" },
      children: [
        {
          for: "place",
          in: "workspaces",
          body: [
            {
              type: "column",
              props: { align: "center", gap: 6 },
              children: [
                {
                  if: "place.current && place.windows == 0 && state.view != 'wuxian'",
                  then: [
                    words("time", { expr: "time.text" }, { style: "display", color: "text" }),
                    words("name", { expr: "place.name == '' ? tr('ground.workspace', {'number': place.workspace}) : place.name" }, { style: "label" }),
                    { type: "box", id: at("gap"), props: { height: 12 } },
                    { type: "row", id: at("begin"), props: { gap: 6, align: "center" }, children: [{ type: "box", id: at("begin.keys"), props: { padding_x: 7, padding_y: 2, radius: 5, border_width: 1, border_color: "border" }, children: [words("begin.keys.words", say("keys"))] }, words("begin.words", say("begin"))] },
                  ],
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
