# The design of odesk

[中文](design.zh.md)

A desktop for people and agents. Either uses all of it; neither goes through the other.

## Three processes

| | Does | When it ends |
|---|---|---|
| **odesk** (`modules/core`, `modules/agent`, `apps/odesk`) | The display, every window's place and picture, who is typed to, what there is and what is done, who may do it | The desktop ends |
| **odesk-shell** (`apps/shell`) | The two layers of the interface, how things move | Within a frame the core draws the desktop plainly; the shell is started again |
| **Programs** | Their own windows (opensal), their own subjects | Their windows go, and nothing else |

The core imports no toolkit. It knows its display through openhal, its programs through opensal, and runs where these do: in a window of Linux, macOS or Windows, or upon a screen of the machine's.

## Facts first

`desktop.state` answers everything there is, with a version; `desktop.wait` answers when that is another. The interface reads the same answers as an agent, so what a person sees an agent can ask. No task needs a picture; `desktop.picture` is for what only looking tells.

## Who may do what

There is one kind of agent; what sets one apart is what it was granted. Two positions there are: the **owner**, the end of responsibility, and the **admin**, who looks after the desktop from day to day.

| | Unasked | Says what others may |
|---|---|---|
| owner: the person, or an agent that is named | everything | of everybody |
| admin | everything; may read what the person points at | of the others, as far as the owner left it to them |
| any other agent | up to its level: `observe` reads, `edit` (the default) does what can be taken back, `open` does everything; and what it was granted | of nobody |

- What an agent may is changed while the desktop runs, and holds at once: `desktop.level`, `desktop.grant` (one operation, a place, a time) and `desktop.take_back`. Grants are written as openas writes them.
- A grant is the owner's to give (openas 5.4). The admin gives what is of a kind the owner left to it, `reversible@desktop.*`; what cannot be taken back or reaches outside is left operation by operation. What else it asks for, and all of it once it has read what others wrote, is one question to the owner; the second time a kind is asked about, one of the answers leaves it to the admin. A grant ends when nobody used it for a week, and after ninety days at the longest.
- What is beyond that the owner is asked about, or the admin in their stead; nobody answers their own question. A yes is for the request that was read, and for no other.
- A program is asked in the agent's name and up to its level (`desktop.request`). What the program would not do unasked, the desktop asks about.
- A question is drawn and heard by the core, over everything. Neither the interface nor a program can write, cover or press it. It says all of what is asked; one too long to be read whole is not put to the person, and whoever asked is told. One press stops every agent, and ends every yes that was not used yet.
- What the person points at is told to nobody who does not ask; who asks gives a reason, is put on record, and the person sees it.

## Several at one desktop

Each who works here has a pointer, a keyboard and a clipboard of their own: the person by their devices, an agent by `desktop.input`. Windows, workspaces and the plane are everybody's.

- **Two in two windows do not meet.** An agent works in the window it names, whether or not it is before others. The person's pointer, what they type to and what they copied are not touched; a window that an agent's act opens does not take their keyboard.
- **A program knows one pointer.** So what one asks of it is done whole, and what several ask, one after another; nothing stays held between two requests. What several agents need for longer they `claim`: a window, or a part of it, by magent's book, as in Meng Studio. Through a program's own operations (`desktop.request`) several work in one window at once, held apart by the program.
- **The person never waits.** A program they pressed in is theirs for two seconds, one they wrote in for ten; an agent is told in how long to ask again. Where they come to a window an agent is at work in, it lets go and is told so.
- **Nothing is written by guess.** Text goes where the agent pressed; where another used the program since, it says where first. It waits a second at the most for a program that is about to want text.
- **An agent's pointer is seen**, with its name and its colour; the core has where it is among the facts (`participants`), the interface draws it.
- **The person's pointer is moved by the displays' provider**, so that moving it needs no picture; the desktop says which it is: the one of the surface beneath it, by its name, as its program drew it, or none; what a hand does to a window at an edge or a title; an arrow. How each looks is a view of the interface's: it gives the desktop a picture of each name at each screen's density, and the pictures of the way from one to another as it goes; the desktop waits a sixtieth of a second for the first of these, and no longer. Without an interface the names are the provider's, or the desktop gives one that is drawn. The screen it leaves shows none.

## Several screens

The screens lie beside one another as the person put them (`desktop.screen`), and touch. The first has the interface. In the workspace view each shows a workspace of its own; upon the plane there is one camera, and the plane goes on from one screen to the next.

- Each is drawn by itself, at its own density and pace; one that is slow holds up no other. A window is as sharp as the screen that has the most of it.
- What a workspace arranges stays upon the screen that shows it: a row of windows that is longer goes on past the edge unseen, not upon the next screen. A window that lies free is drawn upon both where it lies across the edge.
- What the desktop asks its person is upon every screen. Where there is no interface the desktop draws the agents' pointers itself, with their names.
- A window carried over the edge goes into the workspace the other screen shows. A workspace that is asked for where another screen has it changes places with what this one showed.
- A screen that is unplugged takes nothing with it: its workspace is a key away, and comes up there again when it is back.
- What the desktop asks its person is seen on every one, and answered on any.

## The interface is plugins, changed as it runs

The shell has places (`desk/bar`, `desk/ground`, `desk/find`, `desk/views`, `desk/notices`, `desk/heads`); plugins fill them with views written with omui's builders in TypeScript, evaluated once as they are loaded. A view is given facts and operations by name. Each plugin is an application by its own description (`<name>.app.xdef.ts`, [omui's `app@1`](https://github.com/meng-engine/omui/blob/main/docs/applications.md)) whose places are the desktop's (`places.desk`). The mechanism, its checks and the way agents' acts are shown are [workbench](https://github.com/meng-engine/workbench)'s, which Meng Studio uses too.

- Every file of every plugin is a source an agent reads and edits (`desktop.request` without `window`: the subject `plugin`). An edit is put in at once, with what was open kept; what would not be shown is refused and nothing changes.
- The interface shipped is never written over: a person's own set is kept apart with its history, follows what is shipped where nothing was changed, and goes back to it by one operation. An interface that ends three times within a minute is started as it is shipped.
- A version of the desktop is its interface and how it stands together: light or dark, the workspaces, where each program's windows are. An agent tries another on a branch (`plugin.history.branch`, `.switch`) and comes back; a merge is of the interface alone, and the desktop stands as it stands now; an undo is of what was edited alone.
- The bar, what finds and the notices are the person's way about: an agent that is not the admin is asked about first.
- Questions, the word that stops every agent and the desktop's mark are the core's, and no part of any plugin.

## Programs

What can be started is known by name (`desktop.programs`): applications the person installed, and the programs of a folder, Meng Studio among them. One that is started (`desktop.start`) has a place of its own to come in at, once, which says who it is and on whose behalf it runs; the answer comes when it has come in.

An application is one signed file (`omui app pack`). Installing it checks it and starts it once; the version before is kept, and `desktop.previous` puts it back. The person is asked before an agent installs or goes back.

## Motion

The facts hold where a window will be. The shell says with each frame where it is drawn on its way (`interface.present`); the core composes it there and takes presses there. A shell that is slow holds up neither a program's picture nor a key.
