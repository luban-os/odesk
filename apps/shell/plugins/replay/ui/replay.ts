// The screen as it was, drawn small, over its course: what was done at that moment stands beneath it.
import { box, column, each, event, expr, fmt, given, icon, row, run, select, slider, stack, text, toolButton, tr, view } from "openmui";
import type { Does, Operand } from "openmui";

const state = given("state", {}), then = given("then", {});

const at = (name: string) => `replay.${name}`;
const say = (key: string) => tr(`replay.${key}`);
const words = (id: string, said: Operand<string>, props = {}) => text({ id: at(id), text: said, style: "caption", color: "text_muted", wrap: false, maxLines: 1, ...props });
const press = (id: string, label: Operand<string>, name: Operand<string>, does: Does, props = {}) =>
  toolButton({ id: at(id), label, ...props, onActivated: does }, [icon({ id: at(`${id}.icon`), name, color: "text", size: 16 })]);
const moment = (to: Operand<number>) => run("interface.moment", { to });
const part = (of: Operand) => fmt("{}%", of); // of the screen's width or height

const first = then.index.eq(0), last = then.index.add(1).ge(then.count);
const what = select(then.count.eq(0), say("nothing"), select(then.words.eq(""), say("hand"), then.name.add(" · ").add(then.words)));
const height = expr("728.0 * state.screen[1] / (state.screen[0] == 0 ? 1 : state.screen[0])"); // as the screen's own, 728 wide

export default view("replay", column({ id: "replay.page", width: "100%", height: "100%", align: "center", justify: "center", background: "scrim" }, [
  column({ id: "replay.card", width: 760, background: "surface", radius: 14, shadow: "overlay", padding: 16, gap: 12 }, [
    row({ id: at("head"), align: "center", gap: 10 }, [
      words("title", say("title"), { style: "label", color: "text" }),
      words("when", then.text, { style: "figures", color: "text" }),
      words("what", what, { grow: 1, minWidth: 0 }),
      press("close", say("close"), "close", run("interface.close")),
    ]),
    stack({ id: at("screen"), width: 728, height, background: "surface_variant", radius: 8, clip: true }, [
      each("past", (was) => box({ position: "absolute", left: part(was.left), top: part(was.top), width: part(was.across), height: part(was.down), padding: 2 }, [
        column({ id: at("each.window"), grow: 1, background: "surface", borderColor: select(was.focused, "accent", "border"), borderWidth: select(was.focused, 2, 1), radius: 5, padding: 8 }, [
          words("each.title", was.title, { color: select(was.focused, "text", "text_muted") }),
          words("each.program", was.program, { color: "text_disabled" }),
        ]),
      ])),
    ]),
    row({ id: at("course"), align: "center", gap: 6 }, [
      press("back", say("back"), "chevron_left", moment(then.index.sub(1)), { disabled: first }),
      press("play", select(then.plays, say("pause"), say("play")), select(then.plays, "pause", "play"), run("interface.play"), { disabled: then.count.lt(2) }),
      press("on", say("on"), "chevron_right", moment(then.index.add(1)), { disabled: last }),
      slider({ id: at("moment"), grow: 1, label: say("moment"), min: 0, max: select(then.count.gt(1), then.count.sub(1), 1), step: 1, value: then.index, onChanged: moment(event.value) }),
      words("count", select(then.count.eq(0), "", fmt("{} / {}", then.index.add(1), then.count)), { style: "figures", minWidth: 56, align: "end" }),
    ]),
  ]),
]));
