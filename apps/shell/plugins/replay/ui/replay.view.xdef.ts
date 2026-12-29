// The screen as it was, drawn small, over its course: what was done at that moment stands beneath it.
import { defineView } from "openmui/define";

const at = (name: string) => `replay.${name}`;
const say = (key: string) => ({ expr: `tr('replay.${key}')` });
const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", color: "text_muted", wrap: false, max_lines: 1, ...props } });
const icon = (id: string, name: unknown) => ({ type: "icon", id: at(id), props: { name, color: "text", size: 16 } });
const button = (id: string, label: unknown, press: object, name: unknown, props = {}) => ({ type: "tool_button", id: at(id), props: { label, ...props }, on: { activated: [press] }, children: [icon(`${id}.icon`, name)] });

export default defineView({
  omui: "0.1",
  view: {
    name: "replay",
    signals: { state: { type: "map", provided: true }, then: { type: "map", provided: true } },
    models: { past: { type: "window" } },
    root: {
      type: "column",
      id: "replay.page",
      props: { width: "100%", height: "100%", align: "center", justify: "center", background: "scrim" },
      children: [
        {
          type: "column",
          id: "replay.card",
          props: { width: 760, background: "surface", radius: 14, shadow: "overlay", padding: 16, gap: 12 },
          children: [
            {
              type: "row",
              id: at("head"),
              props: { align: "center", gap: 10 },
              children: [
                words("title", say("title"), { style: "label", color: "text" }),
                words("when", { expr: "then.text" }, { style: "figures", color: "text" }),
                words("what", { expr: "then.count == 0 ? tr('replay.nothing') : then.words == '' ? tr('replay.hand') : then.name + ' · ' + then.words" }, { grow: 1, min_width: 0 }),
                button("close", say("close"), { verb: "interface.close" }, "close"),
              ],
            },
            {
              type: "stack",
              id: at("screen"),
              props: { width: 728, height: { expr: "728.0 * state.screen[1] / (state.screen[0] == 0 ? 1 : state.screen[0])" }, background: "surface_variant", radius: 8, clip: true },
              children: [
                {
                  for: "each",
                  in: "past",
                  body: [
                    {
                      type: "box",
                      props: { position: "absolute", left: { expr: "format('{}%', each.left)" }, top: { expr: "format('{}%', each.top)" }, width: { expr: "format('{}%', each.across)" }, height: { expr: "format('{}%', each.down)" }, padding: 2 },
                      children: [
                        {
                          type: "column",
                          id: at("each.window"),
                          props: { grow: 1, background: "surface", border_color: { expr: "each.focused ? 'accent' : 'border'" }, border_width: 1, radius: 5, padding: 8 },
                          children: [words("each.title", { expr: "each.title" }, { color: { expr: "each.focused ? 'text' : 'text_muted'" } }), words("each.program", { expr: "each.program" }, { color: "text_disabled" })],
                        },
                      ],
                    },
                  ],
                },
              ],
            },
            {
              type: "row",
              id: at("course"),
              props: { align: "center", gap: 6 },
              children: [
                button("back", say("back"), { verb: "interface.moment", args: { to: "then.index - 1" } }, "chevron_left", { disabled: { expr: "then.index == 0" } }),
                button("play", { expr: "then.plays ? tr('replay.pause') : tr('replay.play')" }, { verb: "interface.play" }, { expr: "then.plays ? 'pause' : 'play'" }, { disabled: { expr: "then.count < 2" } }),
                button("on", say("on"), { verb: "interface.moment", args: { to: "then.index + 1" } }, "chevron_right", { disabled: { expr: "then.index + 1 >= then.count" } }),
                { type: "slider", id: at("moment"), props: { grow: 1, label: say("moment"), min: 0, max: { expr: "then.count > 1 ? then.count - 1 : 1" }, step: 1, value: { expr: "then.index" } }, on: { changed: [{ verb: "interface.moment", args: { to: "event.value" } }] } },
                words("count", { expr: "then.count == 0 ? '' : format('{} / {}', then.index + 1, then.count)" }, { style: "figures", min_width: 56, align: "end" }),
              ],
            },
          ],
        },
      ],
    },
  },
});
