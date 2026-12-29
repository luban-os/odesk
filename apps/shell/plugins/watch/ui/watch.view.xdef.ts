// A panel at the desktop's end, the height of the screen: whoever works here above, what was done beneath.
import { defineView } from "openmui/define";

const at = (name: string) => `watch.${name}`;
const say = (key: string, args = "") => ({ expr: `tr('watch.${key}'${args && `, ${args}`})` });
const one = { wrap: false, max_lines: 1 };
const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", color: "text_muted", ...one, ...props } });
const icon = (id: string, name: unknown, props = {}) => ({ type: "icon", id: at(id), props: { name, color: "text_muted", size: 15, ...props } });
const head = (id: string, text: unknown, end: unknown[]) => ({ type: "row", id: at(id), props: { height: 36, padding_x: 16, align: "center", shrink: 0 }, children: [words(`${id}.words`, text, { style: "label", color: "text", grow: 1 }), ...end] });
const button = (id: string, label: unknown, press: object, name: string) => ({ type: "tool_button", id: at(id), props: { label }, on: { activated: [press] }, children: [icon(`${id}.icon`, name)] });

// What was done: when, what, by whom. One that was about a window shows it when it is pressed.
const who = { expr: "(each.actor == 'person' ? tr('watch.you') : each.name) + (each.done ? '' : ' · ' + tr(each.outcome == 'needs-answer' ? 'watch.waits' : 'watch.refused'))" };
const done = (id: string) => ({
  type: "row",
  id: at(id),
  props: { gap: 10, align: "start", grow: 1, min_width: 0 },
  children: [
    words(`${id}.when`, { expr: "each.when" }, { style: "figures", width: 36, shrink: 0 }),
    { type: "column", id: at(`${id}.said`), props: { grow: 1, min_width: 0 }, children: [words(`${id}.words`, { expr: "each.words" }, { color: "text", wrap: true, max_lines: 2 }), words(`${id}.who`, who, { color: { expr: "each.done || each.outcome == 'needs-answer' ? 'text_muted' : 'danger'" } })] },
  ],
});

export default defineView({
  omui: "0.1",
  view: {
    name: "watch",
    signals: { state: { type: "map", provided: true } },
    models: { agents: { type: "agent" }, log: { type: "done" } },
    root: {
      type: "row",
      id: "watch.page",
      props: { width: "100%", height: "100%", justify: "end", pointer_events: "children" },
      children: [
        {
          type: "column",
          id: "watch.panel",
          props: { width: 380, height: "100%", background: "surface", shadow: "overlay", clip: true },
          children: [
            head("agents", say("title"), [
              { if: "state.stopped", then: [words("stopped", say("stopped"), { color: "warning" })] },
              button("replay", say("replay"), { verb: "interface.open", args: { view: "'replay'" } }, "history"),
              button("close", say("close"), { verb: "interface.close" }, "close"),
            ]),
            { if: "size(agents) == 0", then: [words("nobody", say("nobody"), { padding_x: 16 })] },
            {
              for: "who",
              in: "agents",
              body: [
                {
                  type: "row",
                  props: { padding_x: 16, padding_y: 8, gap: 12, align: "start", shrink: 0 },
                  children: [
                    { type: "avatar", id: at("who.face"), props: { name: { expr: "who.name" }, participant: { expr: "who.number" }, size: 28 } },
                    {
                      type: "column",
                      id: at("who.words"),
                      props: { grow: 1, min_width: 0, gap: 2 },
                      children: [
                        { type: "row", id: at("who.head"), props: { gap: 8, align: "center" }, children: [words("who.name", { expr: "who.name" }, { style: "label", color: "text" }), words("who.role", { expr: "who.position == '' ? '' : tr('watch.' + who.position)" }, { grow: 1, min_width: 0 }), words("who.when", { expr: "who.when" }, { style: "figures" })] },
                        words("who.last", { expr: "who.last == '' ? tr('watch.yet') : who.last" }, { color: { expr: "who.done ? 'text' : 'danger'" }, wrap: true, max_lines: 2 }),
                        { if: "who.windows > 0", then: [words("who.windows", { expr: "tr('watch.windows', {'count': who.windows})" })] },
                      ],
                    },
                  ],
                },
              ],
            },
            { type: "separator", id: at("line") },
            head("lately", say("lately"), []),
            { if: "size(log) == 0", then: [words("nothing", say("nothing"), { padding_x: 16 })] },
            {
              type: "scroll_view",
              id: at("log"),
              props: { grow: 1, min_height: 0, label: say("lately") },
              children: [
                {
                  type: "column",
                  id: at("rows"),
                  props: { padding_x: 8, padding_bottom: 12 },
                  children: [
                    {
                      for: "each",
                      in: "log",
                      body: [
                        {
                          type: "box",
                          props: { width: "100%" },
                          children: [
                            {
                              if: "each.window > 0",
                              then: [{ type: "tool_button", id: at("each.show"), props: { label: { expr: "each.words" }, width: "100%", height: "auto", padding_x: 8, padding_y: 5, justify: "start" }, on: { activated: [{ verb: "desktop.focus", args: { window: "each.window" } }] }, children: [done("of_a_window")] }],
                              else: [{ type: "row", id: at("each.about"), props: { width: "100%", padding_x: 8, padding_y: 5 }, children: [done("of_none")] }],
                            },
                          ],
                        },
                      ],
                    },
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
