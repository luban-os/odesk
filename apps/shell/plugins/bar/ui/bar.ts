// The strip: three parts, the middle one as wide whatever it says, so that nothing moves as a title changes.
import { avatar, box, call, each, fmt, given, icon, model, more, row, run, select, text, toolButton, tr, view, when } from "openmui";
import type { Operand } from "openmui";

const state = given("state", {}), time = given("time", {}), room = given("room", {});
const open = given("open", "");
const agents = model("agents");

const at = (name: string) => `bar.${name}`;
const say = (key: string, args = {}) => tr(`bar.${key}`, args);
const words = (id: string, said: Operand<string>, props = {}) => text({ id: at(id), text: said, style: "caption", color: "text_muted", wrap: false, maxLines: 1, ...props });
const sign = (id: string, name: string, props = {}) => icon({ id: at(id), name, color: "text_muted", size: 15, ...props });
// The two sides are as wide as each other where there is room; where there is not, the middle gives way before what they say.
const side = { grow: 1, basis: 0, height: "100%", align: "center", gap: 4 } as const;

const plane = state.view.eq("wuxian"); // the plane with everything on it is what is seen
const wide = state.screen.at(0).ge(600); // a title has room to be read

export default view("bar", row({ id: "bar.strip", width: "100%", height: 36, align: "center", paddingX: 8, gap: 8, background: "surface" }, [
  row({ id: at("start"), ...side, justify: "start", overflow: "fold", minWidth: room.start.add(64) }, [
    box({ id: at("kept"), width: room.start, shrink: 0 }), // where the desktop itself writes
    when(plane,
      toolButton({ id: at("back"), label: say("back"), selected: true, onActivated: run("desktop.show", { workspace: state.current }) }, [sign("back.icon", "group")]),
      toolButton({ id: at("overview"), label: say("everything"), onActivated: run("desktop.overview") }, [sign("overview.icon", "group")])),
    each("workspaces", (place) =>
      toolButton({
        label: say("workspace", { number: place.workspace, windows: place.windows }), selected: place.current.and(plane.not()),
        onActivated: run("desktop.show", { workspace: place.workspace }),
        priority: select(place.current, 2, 1),
      }, [words("place.name", select(place.name.eq(""), fmt("{}", place.workspace), place.name), { style: "label", color: select(place.current, "text", "text_muted") })])),
    more({ id: at("start.more"), label: say("more") }),
  ]),
  row({
    id: at("front"), width: 360, shrink: 1, minWidth: 60, height: 24, paddingX: 10, gap: 8, align: "center", justify: "center", background: "background", radius: 7, clip: true, label: say("find"),
    onPress: run("interface.open", { view: "find" }),
  }, [
    sign("front.icon", "search", { size: 13 }),
    when(wide, [
      words("front.title", select(state.front.title.eq(""), say("nothing"), state.front.title), { grow: 1, minWidth: 0, align: "center" }),
      words("front.keys", say("keys"), { color: "text_disabled", shrink: 0 }),
    ]),
  ]),
  row({ id: at("end"), ...side, justify: "end" }, [
    when(call("size", agents).gt(0),
      toolButton({ id: at("agents"), label: say("agents"), selected: open.eq("watch"), onActivated: run("interface.open", { view: "watch" }) }, [
        each(agents, (who) => avatar({ name: who.name, participant: who.number, size: 20 })),
      ])),
    words("time", time.text, { style: "figures", color: "text" }),
  ]),
]));
