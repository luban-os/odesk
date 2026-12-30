// The pointer: opensal's names, each a shape upon a grid of 24, and where it points. `d` of one becomes `d` of the next, which
// is how an arrow turns into a hand.
import { add, box, expr, given, mul, path, select, spinner, sub, view, when } from "openmui";

const pointer = given("pointer", { name: "default", pressed: false, sought: false, ink: "" });

// The arrow has its left edge upright, its right one at 45 degrees, its tail from the middle of its base.
const arrow = "M2.4 1 L14.2 13.2 L9.6 15.2 L12.5 20.9 L8.94 22.7 L5.94 16.84 L2.4 18.4 Z";
const across = "M1.4 12 L6.8 7.4 L6.8 10.4 L17.2 10.4 L17.2 7.4 L22.6 12 L17.2 16.6 L17.2 13.6 L6.8 13.6 L6.8 16.6 Z";
const closed = "M5 13 Q5 9.6 7.4 9.6 Q8 8.4 9.8 8.4 Q11.4 8.4 11.9 9.4 Q12.4 8.4 13.9 8.4 Q15.5 8.4 15.9 9.5 Q16.4 8.8 17.6 8.8 Q19.6 8.8 19.6 11 L19.6 15.2 Q19.6 21 13.8 21 L11.4 21 Q5 21 5 15.4 Z";
type Shape = { d: string; at: [number, number]; turned?: number; fingers?: string };
const shapes: { [name: string]: Shape } = {
  default: { d: arrow, at: [2, 1] },
  text: { d: "M8.4 2.4 L15.6 2.4 L15.6 4.6 L13.6 4.6 L13.6 19.4 L15.6 19.4 L15.6 21.6 L8.4 21.6 L8.4 19.4 L10.4 19.4 L10.4 4.6 L8.4 4.6 Z", at: [12, 12] },
  pointer: { d: "M7 3.2 Q7 1 9.1 1 Q11.2 1 11.2 3.2 L11.2 9.4 Q11.2 8.4 12.8 8.4 Q14.4 8.4 14.4 9.9 Q14.4 9.2 16 9.2 Q17.6 9.2 17.6 10.7 Q17.6 10.2 19.1 10.2 Q20.6 10.2 20.6 11.8 L20.6 16.6 Q20.6 22.4 15 22.4 L11 22.4 Q7.6 22.4 6 19.8 L2.8 14.6 Q2.2 13.4 3.2 12.8 Q4.2 12.2 5.2 13.2 L7 15 Z", at: [9.1, 1], fingers: "M11.2 9.8 L11.2 13 M14.4 10.2 L14.4 13.2 M17.6 11 L17.6 13.4" },
  grab: { d: "M5 11.4 L5 7.4 Q5 5.6 6.6 5.6 Q8.2 5.6 8.2 7.4 L8.2 5 Q8.2 3.2 9.8 3.2 Q11.4 3.2 11.4 5 L11.4 4.4 Q11.4 2.6 13 2.6 Q14.6 2.6 14.6 4.4 L14.6 5.6 Q14.6 3.8 16.2 3.8 Q17.8 3.8 17.8 5.6 L17.8 12.4 L19.4 10.4 Q20.4 9.2 21.4 10 Q22.4 10.8 21.6 12 L18.4 17.4 Q16.6 21 12.6 21 L10.6 21 Q5 21 5 15.4 Z", at: [12, 11], fingers: "M8.2 7.6 L8.2 12.4 M11.4 5.4 L11.4 12 M14.6 6 L14.6 12.2" },
  grabbing: { d: closed, at: [12, 14], fingers: "M8.6 10.4 L8.6 13 M12 10 L12 13 M15.7 10.4 L15.7 13" },
  move: { d: "M12 1.2 L15.8 5.4 L13.6 5.4 L13.6 10.4 L18.6 10.4 L18.6 8.2 L22.8 12 L18.6 15.8 L18.6 13.6 L13.6 13.6 L13.6 18.6 L15.8 18.6 L12 22.8 L8.2 18.6 L10.4 18.6 L10.4 13.6 L5.4 13.6 L5.4 15.8 L1.2 12 L5.4 8.2 L5.4 10.4 L10.4 10.4 L10.4 5.4 L8.2 5.4 Z", at: [12, 12] },
  "ew-resize": { d: across, at: [12, 12] },
  "ns-resize": { d: across, at: [12, 12], turned: 90 },
  "nwse-resize": { d: across, at: [12, 12], turned: 45 },
  "nesw-resize": { d: across, at: [12, 12], turned: -45 },
  crosshair: { d: "M10.4 1.4 L13.6 1.4 L13.6 10.4 L22.6 10.4 L22.6 13.6 L13.6 13.6 L13.6 22.6 L10.4 22.6 L10.4 13.6 L1.4 13.6 L1.4 10.4 L10.4 10.4 Z", at: [12, 12] },
  wait: { d: "", at: [12, 12] },
  progress: { d: arrow, at: [2, 1] },
  "not-allowed": { d: "", at: [12, 12] },
  help: { d: arrow, at: [2, 1] },
};
// What is of the shape the pointer is now: from a table of them all, by its name.
const of = <T extends string | number>(what: (shape: Shape) => T) => {
  const said = (value: T) => (typeof value === "string" ? `'${value}'` : value);
  return expr<T>(`{${Object.entries(shapes).map(([name, shape]) => `'${name}': ${said(what(shape))}`).join(", ")}}[pointer.name]`);
};

const is = (...names: string[]) => names.slice(1).reduce((all, name) => all.or(pointer.name.eq(name)), pointer.name.eq(names[0]!));
// The person's is light with a dark edge; an agent's is its colour with a light one.
const theirs = pointer.ink.ne("");
const paper = select(theirs, pointer.ink, "#ffffff"), ink = select(theirs, "#ffffff", "#1b1e25"), mark = "#5e9cff";
const line = { stroke: ink, strokeWidth: 1.2, viewBox: "0 0 24 24", motion: { use: "default.surface", placement: "animate" } } as const;
const ring = "M12 3 A9 9 0 1 1 11.99 3 Z";

// What points is the middle of the ground, whatever the shape and however large. A part of the grid lies, and is as large, as
// that asks; so all of it goes from one to another at once, and never away from what it points at.
const middle = 64;
const at = [of((shape) => shape.at[0]), of((shape) => shape.at[1])] as const;
const scale = select(pointer.sought, 2.4, select(pointer.pressed, 0.88, 1));
const part = (left = 0, top = 0, side = 24) => {
  const lies = (axis: 0 | 1, from: number) => add(middle - side / 2, mul(sub(from + side / 2, at[axis]), scale));
  return { position: "absolute", left: lies(0, left), top: lies(1, top), width: side, height: side, scale } as const;
};

// Drawn for some of the names; for the others it is nothing, and goes there as it goes from one shape to another.
const only = (names: string[], d: string) => select(is(...names), d, "");
const bar = `${ring} M5.8 5.8 L18.2 18.2`;
const rings = select(is("wait"), ring, only(["not-allowed"], bar));

export default view("pointer", box({ id: "pointer.ground", width: 2 * middle, height: 2 * middle }, [
  box({ id: "pointer.hot", position: "absolute", left: middle, top: middle, width: 0, height: 0 }),
  path({ id: "pointer.shape", ...part(), ...line, fill: paper, d: of((shape) => shape.d), rotation: of((shape) => shape.turned ?? 0) }),
  path({ id: "pointer.fingers", ...part(), ...line, d: of((shape) => shape.fingers ?? "") }),
  // Waiting: a ring, a part of it going round. Not here: a ring and the bar across it.
  path({ id: "pointer.ring.edge", ...part(), ...line, strokeWidth: 5.4, d: rings }),
  path({ id: "pointer.ring", ...part(), ...line, stroke: paper, strokeWidth: 3, d: rings }),
  when(is("wait"), spinner({ id: "pointer.wait", ...part(1.5, 1.5, 21), size: 21 })),
  // Busy, and still of use: the arrow with a small ring beside it.
  path({ id: "pointer.busy.edge", ...part(13, 13, 11), ...line, strokeWidth: 8, d: only(["progress"], ring) }),
  path({ id: "pointer.busy.ring", ...part(13, 13, 11), ...line, stroke: paper, strokeWidth: 4.4, d: only(["progress"], ring) }),
  when(is("progress"), spinner({ id: "pointer.busy", ...part(13.4, 13.4, 10.2), size: 10.2 })),
  // Something to be told: the arrow and a question.
  path({ id: "pointer.help.badge", ...part(13, 11, 12), ...line, fill: mark, strokeWidth: 2.2, d: only(["help"], "M12 1.5 A10.5 10.5 0 1 1 11.99 1.5 Z") }),
  path({ id: "pointer.help.mark", ...part(13, 11, 12), ...line, stroke: "#ffffff", strokeWidth: 2.8, d: only(["help"], "M8.4 9.4 A3.6 3.6 0 1 1 12.2 12.9 L12 14.4 M12 18 L12 18.1") }),
]));
