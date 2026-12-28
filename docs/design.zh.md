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

| 角色 | 不必先问 | 先问 |
|---|---|---|
| 人 | 一切 | — |
| `admin` | 一切；可以读人指着什么 | — |
| `ordinary` | 能撤回的 | 不能撤回的 |
| `owner` | 读；停止所有 Agent | 它要改变的一切 |
| `observer` | 读 | 没有：直接拒绝 |

- 问题由核心画、由核心收，在一切之上。界面和程序都不能改写、遮挡或按下它；按一下就停止所有 Agent。
- 人指着什么，不会告诉没有来问的；来问的要写明理由，记录在案，人看得见。

## 界面由插件组成

界面有几个位置（`bar`、`ground`、`find`、`views`、`notices`、`heads`），插件用 TypeScript 写成数据形式的视图放进去。视图按名字得到事实与操作。插件的机制、检查，以及 Agent 的动作怎样显示，来自 [workbench](https://github.com/meng-engine/workbench)，Meng Studio 用的是同一个。

## 移动

事实记录窗口最终在哪里。窗口移动时，界面每帧说出它此刻画在哪里（`interface.present`），核心照此合成，也照此接收按压。界面慢，既不耽误程序的画面，也不耽误按键。
