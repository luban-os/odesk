// A panel at the desktop's end, the height of the screen: whoever works here above, what was done beneath.
import { add, avatar, box, call, column, each, given, icon, model, row, run, scrollView, select, separator, text, toolButton, tr, view, when } from "openmui";
import type { Children, Does, Operand, Row } from "openmui";

const state = given("state", {});
const agents = model("agents"), log = model("log");

const at = (name: string) => `watch.${name}`;
const say = (key: string, args = {}) => tr(`watch.${key}`, args);
const words = (id: string, said: Operand<string>, props = {}) => text({ id: at(id), text: said, style: "caption", color: "text_muted", wrap: false, maxLines: 1, ...props });
const press = (id: string, label: Operand<string>, name: string, does: Does) => toolButton({ id: at(id), label, onActivated: does }, [icon({ id: at(`${id}.icon`), name, color: "text_muted", size: 15 })]);
const head = (id: string, said: Operand<string>, end: Children[]) =>
  row({ id: at(id), height: 36, paddingX: 16, align: "center", shrink: 0 }, [words(`${id}.words`, said, { style: "label", color: "text", grow: 1 }), ...end]);

const works = (who: Row) => row({ paddingX: 16, paddingY: 8, gap: 12, align: "start", shrink: 0 }, [
  avatar({ id: at("who.face"), name: who.name, participant: who.number, size: 28 }),
  column({ id: at("who.words"), grow: 1, minWidth: 0, gap: 2 }, [
    row({ id: at("who.head"), gap: 8, align: "center" }, [
      words("who.name", who.name, { style: "label", color: "text" }),
      words("who.role", select(who.position.eq(""), "", tr(add("watch.", who.position))), { grow: 1, minWidth: 0 }),
      words("who.when", who.when, { style: "figures" }),
    ]),
    words("who.last", select(who.last.eq(""), say("yet"), who.last), { color: select(who.done, "text", "danger"), wrap: true, maxLines: 2 }),
    when(who.windows.gt(0), words("who.windows", say("windows", { count: who.windows }))),
  ]),
]);

// What was done: when, what, by whom.
const done = (id: string, act: Row) => {
  const waits = act.outcome.eq("needs-answer");
  const by = select(act.actor.eq("person"), say("you"), act.name);
  return row({ id: at(id), gap: 10, align: "start", grow: 1, minWidth: 0 }, [
    words(`${id}.when`, act.when, { style: "figures", width: 36, shrink: 0 }),
    column({ id: at(`${id}.said`), grow: 1, minWidth: 0 }, [
      words(`${id}.words`, act.words, { color: "text", wrap: true, maxLines: 2 }),
      words(`${id}.who`, by.add(select(act.done, "", add(" · ", tr(select(waits, "watch.waits", "watch.refused"))))), { color: select(act.done.or(waits), "text_muted", "danger") }),
    ]),
  ]);
};

export default view("watch", row({ id: "watch.page", width: "100%", height: "100%", justify: "end", pointerEvents: "children" }, [
  column({ id: "watch.panel", width: 380, height: "100%", background: "surface", shadow: "overlay", clip: true }, [
    head("agents", say("title"), [
      when(state.stopped, words("stopped", say("stopped"), { color: "warning" })),
      press("replay", say("replay"), "history", run("interface.open", { view: "replay" })),
      press("close", say("close"), "close", run("interface.close")),
    ]),
    when(call("size", agents).eq(0), words("nobody", say("nobody"), { paddingX: 16, paddingBottom: 12 })),
    each(agents, (who) => works(who)),
    separator({ id: at("line") }),
    head("lately", say("lately"), []),
    when(call("size", log).eq(0), words("nothing", say("nothing"), { paddingX: 16 })),
    scrollView({ id: at("log"), grow: 1, minHeight: 0, label: say("lately") }, [
      column({ id: at("rows"), paddingX: 8, paddingBottom: 12 }, [
        // One that was about a window shows it when it is pressed.
        each(log, (act) => box({ width: "100%" }, [
          when(act.window.gt(0),
            toolButton({ id: at("each.show"), label: act.words, width: "100%", height: "auto", paddingX: 8, paddingY: 5, justify: "start", onActivated: run("desktop.focus", { window: act.window }) }, [done("of_a_window", act)]),
            row({ id: at("each.about"), width: "100%", paddingX: 8, paddingY: 5 }, [done("of_none", act)])),
        ])),
      ]),
    ]),
  ]),
]));
