// What a desktop's own interface says to it, frame by frame: only the place it is let in at has these. What people and
// agents ask of a desktop is desktop.ops.xdef.ts. ops-gen makes the table and the listings.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "interface",
  module: "odesk.client",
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
      effect: "read",
      summary: "Where windows are drawn now: every one that is not where the facts of `version` say; the others are there",
      params: [
        { name: "version", type: "integer", doc: "the facts it was drawn from" },
        { name: "windows", type: "json", doc: "each [window, x, y, width, height, opacity], logical pixels of the screen, a title with it" },
      ],
      result: "json",
      cost: "instant",
      examples: [{ op: "interface.present", version: 0, windows: [] }],
    },
    {
      name: "interface.room",
      effect: "reversible",
      summary: "What of the screen the interface keeps for itself, a bar's height: windows are arranged beside it, but one that is fullscreen",
      params: [{ name: "kept", type: "json", doc: "[top, right, bottom, left], logical pixels" }],
      result: "json",
      cost: "instant",
      undo: "none: said again with what was kept before; nothing is when the interface ends",
      examples: [{ op: "interface.room", kept: [36, 0, 0, 0] }],
    },
    {
      name: "interface.type",
      effect: "reversible",
      summary: "The interface is typed to, for what it shows a person writes in; or no longer, and who was typed to is again. Super and the space bar say so too, and it is given that stroke",
      params: [{ name: "on", type: "bool", doc: "whether it is" }],
      result: "json",
      cost: "instant",
      undo: "the same with the other",
      examples: [{ op: "interface.type", on: false }],
    },
    {
      name: "interface.style",
      effect: "reversible",
      summary: "The colours of what the desktop draws by itself: titles, edges, the ground where the interface is not",
      params: [{ name: "colours", type: "json", doc: "any of `ground`, `space`, `title`, `title_focused`, `ink`, `ink_focused`, `edge`, `close`, each \"#rrggbb\"" }],
      result: "json",
      cost: "instant",
      undo: "none: said again with the colours before",
      examples: [{ op: "interface.style", colours: { ground: "#16181d" } }],
    },
    {
      name: "interface.pointer",
      effect: "read",
      summary: "The person's pointer as it is, once it is of another version than `since`: what it is called, whether something is pressed, whether it is sought (its person shakes it), upon which screen and where. For who draws it",
      params: [
        { name: "since", type: "integer", doc: "the version an answer gave; none: as it is now", optional: true },
        { name: "places", type: "bool", doc: "it is of another version wherever it moves to as well", optional: true },
        { name: "most", type: "number", doc: "seconds to wait for another, 60 at the most (30)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "interface.pointer" }],
    },
    {
      name: "interface.pointers",
      effect: "reversible",
      summary: "How the person's pointer is drawn, by its name, upon screens of a density. A name without a picture is the system's own, and one that a program drew stays as it is; so it is with all of them when the interface ends",
      params: [
        { name: "scale", type: "number", doc: "device pixels for a logical one" },
        { name: "pictures", type: "json", doc: "each {name, size: [width, height], hot: [x, y], base64}: device pixels, 256 at the most, each blue, green, red and opacity, multiplied by it" },
        { name: "whole", type: "bool", doc: "there are no others, of any density", optional: true },
        { name: "moves", type: "bool", doc: "the way from one to another is drawn too: its first picture is waited for a sixtieth of a second at the most", optional: true },
      ],
      result: "json",
      cost: "instant",
      undo: "said with no picture and `whole`: the system's own again",
      examples: [{ op: "interface.pointers", scale: 1, pictures: [], whole: true }],
    },
  ],
});
