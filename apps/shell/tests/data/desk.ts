// A desktop as it is on a working day: what every fixture and test shows, so that they are compared alike. The shapes are
// `desktop.state`'s and `desktop.log`'s own.
type At = [number, number, number, number];

const window = (number: number, title: string, program: string, workspace: number, at: At, more = {}) => ({ window: number, title, program, run: number, workspace, at, as: "placed", shown: workspace === 2, focused: number === 4, ...more });

export const windows = [
  window(1, "Inbox — 12 new", "mail", 1, [0, 36, 638, 764]),
  window(2, "Tuesday, 29 December", "calendar", 1, [642, 36, 638, 764]),
  window(3, "report.md", "ada", 2, [0, 36, 638, 380]),
  window(4, "The report, second draft", "writer", 2, [642, 36, 638, 764]),
  window(5, "Sources", "ada", 2, [0, 420, 638, 380]),
  window(6, "Build: 214 of 380", "cy", 3, [0, 36, 1280, 764]),
  window(7, "Terminal", "terminal", 3, [0, 36, 638, 764]),
  window(8, "Tests", "cy", 3, [642, 36, 638, 764]),
  window(9, "Photographs of the coast", "photos", 4, [0, 36, 1280, 764]),
  window(10, "Prices, compared", "eve", 5, [0, 36, 638, 764]),
  window(11, "Route to the station", "maps", 5, [642, 36, 638, 380]),
  window(12, "Notes", "notes", 0, [900, 520, 320, 240]),
];
export const workspaces = ["Letters", "Report", "Build", "", "Journey"].map((name, index) => ({ workspace: index + 1, name, rule: "tile", windows: windows.filter((w) => w.workspace === index + 1).length, at: [0, 0, 1280, 800], current: index === 1 }));
export const agents = [
  { name: "ada", actor: "agent:ada", position: "", number: 0, windows: 2, last: "Bring the window “Sources” to the front", done: true, when: "10:06" },
  { name: "cy", actor: "agent:cy", position: "admin", number: 1, windows: 2, last: "Move the window “Tests” to workspace 3", done: true, when: "09:58" },
  { name: "eve", actor: "agent:eve", position: "", number: 2, windows: 1, last: "Close the window “Photographs of the coast”", done: false, when: "09:41" },
];
const done = (number: number, name: string, words: string, when: string, about = 0, outcome = "done") => ({ number, name, actor: name === "the person" ? "person" : `agent:${name}`, words, when, window: about, outcome, done: outcome === "done", text: outcome === "done" ? "" : "reversible is beyond the cap read", at: 0 });
export const log = [
  done(41, "ada", "Bring the window “Sources” to the front", "10:06", 5),
  done(40, "the person", "Show workspace 2", "10:05"),
  done(39, "ada", "Move the window “report.md” to workspace 2", "10:05", 3),
  done(38, "cy", "Move the window “Tests” to workspace 3", "09:58", 8),
  done(37, "cy", "Change workspace 3: Build tile", "09:58"),
  done(36, "eve", "Close the window “Photographs of the coast”", "09:41", 9, "refused"),
  done(35, "the person", "Bring the window “Inbox — 12 new” to the front", "09:40", 1),
];
export const state = { version: 412, view: "workspace", screen: [1280, 800], camera: [0, 0, 1], current: 2, front: { window: 4, title: "The report, second draft", program: "writer" }, trusted: [0, 0, 132, 36], stopped: false, waiting: 1, log: 41 };
export const time = { hours: 10, minutes: 7, text: "10:07" };
const share = (part: number, of: number) => Math.round((part / of) * 10000) / 100;
export const past = windows.filter((w) => w.shown).map((w) => ({ ...w, left: share(w.at[0], 1280), top: share(w.at[1], 800), across: share(w.at[2], 1280), down: share(w.at[3], 800) }));
export const rows = (key: string, all: object[]) => all.map((fields, index) => ({ key: `${key}-${index}`, ...fields }));

// A state of the pointer's view, light and dark: one of opensal's names (§6.5), pressed or looked for; an agent's in its colour.
export const pointer = (name: string, state: { pressed?: boolean; sought?: boolean; ink?: string } = {}) => ({
  theme: ["neutral", "compact"], width: 128, height: 128, signals: { pointer: { name, pressed: false, sought: false, ink: "", ...state } },
  variants: { [`${name}-dark`]: { theme: ["neutral_dark", "compact"] } },
});
