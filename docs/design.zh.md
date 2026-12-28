# odesk 的设计

[English](design.md)

给人和 Agent 的桌面。两者都能使用全部功能，都不经过对方。

## 三种进程

| | 做什么 | 它结束时 |
|---|---|---|
| **odesk**（`modules/core`、`modules/agent`、`apps/odesk`） | 显示器；每个窗口的位置与画面；键盘给谁；有什么、做了什么；谁可以做 | 桌面结束 |
| **odesk-shell**（`apps/shell`） | 界面的两层；东西怎样移动 | 一帧之内由核心画出素的桌面；它被重新启动 |
| **程序** | 自己的窗口（opensal）、自己的主体 | 它的窗口消失，别的不变 |

核心不依赖任何界面工具库。它经 openhal 认识显示器，经 opensal 认识程序，两者能运行的地方它都能运行：Linux、macOS、Windows 的一个窗口里，或机器自己的屏幕上。

## 先有事实

`desktop.state` 回答一切，带一个版本；`desktop.wait` 在版本变化时回答。界面读到的与 Agent 读到的是同一份，所以人看得到的，Agent 都能问到。没有一项任务需要画面；`desktop.picture` 只用于看了才能判断的事。

## 谁可以做什么

Agent 只有一种，不同的是得到的授权。桌面有两个位置：**owner** 是责任的终点，**admin** 日常照看它。

| | 不必先问 | 决定谁能做什么 |
|---|---|---|
| owner：人，或指定的一个 Agent | 一切 | 所有人的 |
| admin | 一切；可以读人指着什么 | 除 owner 与它自己以外的 |
| 其他 Agent | 到自己的等级：`observe` 只读，`edit`（默认）做能撤回的，`open` 做一切；加上得到的授权 | 谁的也不能 |

- 一个 Agent 能做什么，在桌面运行时就能改，立即生效：`desktop.level`、`desktop.grant`（一个操作、一处地方、一段时间）与 `desktop.take_back`。授权的写法是 openas 的。
- 超出的先问 owner，或由 admin 代答；谁也不能答复自己的问题。准许的只是读到的那一条请求。
- 程序以 Agent 的名义被询问，至多到它的等级（`desktop.request`）。程序不肯不问就做的，由桌面来问人。
- 问题由核心画、由核心收，在一切之上。界面和程序都不能改写、遮挡或按下它。它说出所请求的全部内容；长到读不完的不拿去问人，请求者得到原因。按一下就停止所有 Agent，还没有用掉的许可同时作废。
- 人指着什么，不会告诉没有来问的；来问的要写明理由，记录在案，人看得见。

## 界面由插件组成，运行中就能改

界面有几个位置（`desk/bar`、`desk/ground`、`desk/find`、`desk/views`、`desk/notices`、`desk/heads`），插件用 TypeScript 写成数据形式的视图放进去。视图按名字得到事实与操作。每个插件都是一个有自己说明的应用（`<名字>.app.xdef.ts`，[omui 的 `app@1`](https://github.com/meng-engine/omui/blob/main/docs/applications.md)），它的位置是桌面的（`places.desk`）。插件的机制、检查，以及 Agent 的动作怎样显示，来自 [workbench](https://github.com/meng-engine/workbench)，Meng Studio 用的是同一个。

- 每个插件的每个文件都能由 Agent 读与改（不带 `window` 的 `desktop.request`：主体 `plugin`）。改动立即换上，打开着的保持原样；显示不出来的被拒绝，什么也不变。
- 自带的界面不会被覆盖：每个人自己的一份另外保存，带着历史；没改过的跟随自带的，一个操作就回到自带的样子。界面一分钟内结束三次，就按自带的样子启动。
- 桌面的一个版本是它的界面加上桌面的布置：明暗、工作区、每个程序的窗口在哪里。Agent 可以在分支上试另一种（`plugin.history.branch`、`.switch`）再回来；合并只合并做出来的界面，布置保持现在的样子；撤回只撤回改过的那一处。
- 状态栏、查找与通知是人找路的地方：不是 admin 的 Agent 要改它们，先问。
- 问题、停止所有 Agent 的按钮与桌面的标志属于核心，不在任何插件里。

## 程序

能启动什么，按名字列出（`desktop.programs`）：这个人安装的应用，以及一个文件夹里的程序，Meng Studio 也在其中。启动的程序（`desktop.start`）有一个只用一次的入口，入口说明它是谁、替谁运行；它进来之后才答复。

一个应用是一个签过名的文件（`omui app pack`）。安装时检查它并试着启动一次，保留上一版，`desktop.previous` 换回去。Agent 要安装或换回，先问人。

## 移动

事实记录窗口最终在哪里。窗口移动时，界面每帧说出它此刻画在哪里（`interface.present`），核心照此合成，也照此接收按压。界面慢，既不耽误程序的画面，也不耽误按键。
