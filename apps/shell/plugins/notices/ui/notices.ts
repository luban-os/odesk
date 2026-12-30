import { avatar, button, column, each, icon, row, run, text, toolButton, tr, view, when } from "openmui";

const at = (name: string) => `notices.${name}`;

export default view("notices", column({ id: "notices.page", width: "100%", height: "100%", align: "center", justify: "end", gap: 8, padding: 20, pointerEvents: "children" }, [
  each("notices", (notice) => row({ gap: 10, align: "center", maxWidth: 520, paddingLeft: 14, paddingRight: 6, paddingY: 6, background: "surface", radius: 10, shadow: "overlay" }, [
    when(notice.name.eq(""),
      icon({ id: at("each.icon"), name: "alert", color: notice.tone, size: 16 }),
      avatar({ id: at("each.face"), name: notice.name, participant: notice.participant, size: 22 })),
    column({ id: at("each.words"), shrink: 1, minWidth: 0 }, [
      when(notice.name.ne(""), text({ id: at("each.who"), text: tr("notices.asks", { name: notice.name }), style: "caption", color: "text_muted", wrap: false, maxLines: 1 })),
      text({ id: at("each.text"), text: notice.text, style: "caption", color: "text", maxLines: 3 }),
    ]),
    when(notice.window.gt(0), button({ id: at("each.show"), text: tr("notices.show"), shrink: 0, onActivated: run("interface.go_there", { id: notice.id }) })),
    toolButton({ id: at("each.close"), label: tr("notices.close"), shrink: 0, onActivated: run("interface.dismiss", { id: notice.id }) }, [
      icon({ id: at("each.close.icon"), name: "close", color: "text_muted", size: 15 }),
    ]),
  ])),
]));
