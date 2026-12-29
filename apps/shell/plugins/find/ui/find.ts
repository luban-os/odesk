import { catalogPalette, run, tr, view } from "openmui";

export default view("find", catalogPalette({ id: "find.field", set: "desktop", open: true, label: tr("find.label"), placeholder: tr("find.placeholder"), onClosed: run("interface.close") }));
