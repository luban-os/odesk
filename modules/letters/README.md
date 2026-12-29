# odesk.letters

A line of text as a picture, in any language the machine has letters for: what the desktop writes by itself — the names of windows, and what a person is asked — when nothing finer draws. Shaped by HarfBuzz and drawn by [mrender](https://github.com/meng-engine/mrender) on the CPU; no toolkit.

```cpp
odesk::Desktop::Options options;
options.writes = odesk::letters();
```

The core is whole without it: it then writes small Latin letters.
