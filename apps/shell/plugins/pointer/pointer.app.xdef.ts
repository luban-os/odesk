// pointer: how the person's pointer looks, and how it goes from one shape to another. The displays' provider moves what is
// drawn here, so nothing of it is late to the hand.
import { defineApp } from "omui/define";

export default defineApp({
  name: "pointer",
  summary: "The person's pointer: its shapes, a press, waiting, and larger where it is looked for",
  version: "0.1.0",
  places: { desk: { pointer: [{ id: "pointer", view: "ui/pointer.ts" }] } },
  effects: ["read"],
});
