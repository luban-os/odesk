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

| Role | Unasked | Asked about |
|---|---|---|
| the person | everything | — |
| `admin` | everything; may read what the person points at | — |
| `ordinary` | what can be taken back | what cannot |
| `owner` | reads; stops everybody | whatever it would change |
| `observer` | reads | nothing: it is refused |

- A question is drawn and heard by the core, over everything. Neither the interface nor a program can write, cover or press it, and one press stops every agent.
- What the person points at is told to nobody who does not ask; who asks gives a reason, is put on record, and the person sees it.

## The interface is plugins

The shell has places (`bar`, `ground`, `find`, `views`, `notices`, `heads`); plugins fill them with views written as data in TypeScript. A view is given facts and operations by name. The mechanism, its checks and the way agents' acts are shown are [workbench](https://github.com/meng-engine/workbench)'s, which Meng Studio uses too.

## Motion

The facts hold where a window will be. The shell says with each frame where it is drawn on its way (`interface.present`); the core composes it there and takes presses there. A shell that is slow holds up neither a program's picture nor a key.
