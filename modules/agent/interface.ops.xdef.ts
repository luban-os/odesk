// What a desktop's own interface says to it, frame by frame: only the place it is let in at has these. What people and
// agents ask of a desktop is desktop.ops.xdef.ts. ops-gen makes the table and the listings.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "interface",
  module: "odesk.agent",
  partition: "interface_catalog",
  namespace: "odesk::interface_catalog",
  doc: "The desktop's interface: a program that draws a layer beneath the windows and one above, and says where windows are drawn while they move. The windows' pictures are the desktop's to put there; what is on the desktop is the subject `desktop`.",
  generated: "src/catalog",
  tasks: [
    {
      name: "take-over-the-ways",
      summary: "Draw windows' ways yourself from now on",
      doc: "interface.present once, of the version read and with no window: after that a window put elsewhere waits, a sixteenth of a second at most, for the way it is given.",
      steps: [{ op: "interface.present", version: 0, windows: [] }],
    },
  ],
  operations: [
    {
      name: "interface.present",
      effect: "reversible",
      summary: "Where windows are drawn now: every one that is not where the facts of `version` say; the others are there",
      params: [
        { name: "version", type: "integer", doc: "the facts it was drawn from" },
        { name: "windows", type: "json", doc: "each [window, x, y, width, height, opacity], logical pixels of the screen, a title with it" },
      ],
      result: "json",
      cost: "instant",
      undo: "none: the next one takes its place, and none stays when the interface ends",
      examples: [{ op: "interface.present", version: 0, windows: [] }],
    },
    {
      name: "interface.style",
      effect: "reversible",
      summary: "The colours of what the desktop draws by itself: titles, edges, the ground where the interface is not",
      params: [{ name: "colours", type: "json", doc: "any of `ground`, `space`, `title`, `title_focused`, `ink`, `edge`, `close`, each \"#rrggbb\"" }],
      result: "json",
      cost: "instant",
      undo: "none: said again with the colours before",
      examples: [{ op: "interface.style", colours: { ground: "#16181d" } }],
    },
  ],
});
