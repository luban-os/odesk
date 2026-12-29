// The strip: three parts, the middle one as wide whatever it says, so that nothing moves as a title changes.
import { defineView } from "openmui/define";

const at = (name: string) => `bar.${name}`;
const say = (key: string, args = "") => ({ expr: `tr('bar.${key}'${args && `, ${args}`})` });
const one = { wrap: false, max_lines: 1 };
const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", color: "text_muted", ...one, ...props } });
const icon = (id: string, name: unknown, props = {}) => ({ type: "icon", id: at(id), props: { name, color: "text_muted", size: 15, ...props } });
// The two sides are as wide as each other where there is room; where there is not, the middle gives way before what they say.
const side = (id: string, justify: string, children: unknown[], props = {}) => ({ type: "row", id: at(id), props: { grow: 1, basis: 0, height: "100%", align: "center", justify, gap: 4, ...props }, children });

export default defineView({
  omui: "0.1",
  view: {
    name: "bar",
    signals: {
      state: { type: "map", provided: true },
      time: { type: "map", provided: true },
      open: { type: "string", provided: true },
      room: { type: "map", provided: true },
    },
    models: { workspaces: { type: "workspace" }, agents: { type: "agent" } },
    root: {
      type: "row",
      id: "bar.strip",
      props: { width: "100%", height: 36, align: "center", padding_x: 8, gap: 8, background: "surface" },
      children: [
        side("start", "start", [
          { type: "box", id: at("kept"), props: { width: { expr: "room.start" }, shrink: 0 } }, // where the desktop itself writes
          {
            if: "state.view == 'wuxian'",
            then: [{ type: "tool_button", id: at("back"), props: { label: say("back"), selected: true }, on: { activated: [{ verb: "desktop.show", args: { workspace: "state.current" } }] }, children: [icon("back.icon", "group")] }],
            else: [{ type: "tool_button", id: at("overview"), props: { label: say("everything") }, on: { activated: [{ verb: "desktop.overview" }] }, children: [icon("overview.icon", "group")] }],
          },
          {
            for: "place",
            in: "workspaces",
            body: [
              {
                type: "tool_button",
                props: {
                  label: say("workspace", "{'number': place.workspace, 'windows': place.windows}"),
                  selected: { expr: "place.current && state.view != 'wuxian'" },
                },
                on: { activated: [{ verb: "desktop.show", args: { workspace: "place.workspace" } }] },
                children: [words("place.name", { expr: "place.name == '' ? format('{}', place.workspace) : place.name" }, { style: "label", color: { expr: "place.current ? 'text' : 'text_muted'" } })],
              },
            ],
          },
          { type: "more", id: at("start.more"), props: { label: say("more") } },
        ], { overflow: "fold", min_width: { expr: "room.start" } }),
        {
          type: "row",
          id: at("front"),
          props: { width: 360, shrink: 1, min_width: 60, height: 24, padding_x: 10, gap: 8, align: "center", background: "background", radius: 7, clip: true, label: say("find") },
          on: { press: [{ verb: "interface.open", args: { view: "'find'" } }] },
          children: [icon("front.icon", "search", { size: 13 }), words("front.title", { expr: "state.front.title == '' ? tr('bar.nothing') : state.front.title" }, { grow: 1, min_width: 0, align: "center" }), { if: "state.screen[0] >= 600", then: [words("front.keys", say("keys"), { color: "text_disabled", shrink: 0 })] }],
        },
        side("end", "end", [
          {
            if: "size(agents) > 0",
            then: [
              {
                type: "tool_button",
                id: at("agents"),
                props: { label: say("agents"), selected: { expr: "open == 'watch'" } },
                on: { activated: [{ verb: "interface.open", args: { view: "'watch'" } }] },
                children: [{ for: "who", in: "agents", body: [{ type: "avatar", props: { name: { expr: "who.name" }, participant: { expr: "who.number" }, size: 20 } }] }],
              },
            ],
          },
          words("time", { expr: "time.text" }, { style: "figures", color: "text" }),
        ]),
      ],
    },
  },
});
