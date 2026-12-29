import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "find",
    root: {
      type: "catalog_palette",
      id: "find.field",
      props: { set: "desktop", open: true, label: { tr: "find.label" }, placeholder: { tr: "find.placeholder" } },
      on: { closed: [{ verb: "interface.close" }] },
    },
  },
});
