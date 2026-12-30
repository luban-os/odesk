import { box, column, each, given, row, select, text, tr, view, when } from "openmui";
import type { Operand } from "openmui";

const state = given("state", {}), time = given("time", {});

const at = (name: string) => `ground.${name}`;
const words = (id: string, said: Operand<string>, props = {}) => text({ id: at(id), text: said, style: "caption", color: "text_muted", wrap: false, maxLines: 1, ...props });

export default view("ground", column({ id: "ground.page", width: "100%", height: "100%", align: "center", justify: "center", pointerEvents: "none" }, [
  each("workspaces", (place) => column({ align: "center", gap: 6 }, [
    when(place.current.and(place.windows.eq(0)).and(state.view.ne("wuxian")), [
      words("time", time.text, { style: "display", color: "text" }),
      words("name", select(place.name.eq(""), tr("ground.workspace", { number: place.workspace }), place.name), { style: "label" }),
      box({ id: at("gap"), height: 12 }),
      row({ id: at("begin"), gap: 6, align: "center" }, [
        box({ id: at("begin.keys"), paddingX: 7, paddingY: 2, radius: 5, borderWidth: 1, borderColor: "border_strong" }, [words("begin.keys.words", tr("ground.keys"))]),
        words("begin.words", tr("ground.begin")),
      ]),
    ]),
  ])),
]));
