# Rendering Investigation

## Summary

Keep the current GTK4 shell for now. WebKitGTK is the strongest match for the
request for modern HTML/CSS, but this machine only has the GTK3 `webkit2gtk-4.1`
API; GTK4's `webkitgtk-6.0` pkg-config module is not installed. The isolated
prototype builds, but no runtime numbers are claimed because Xephyr, Xvfb,
xdotool, and xwininfo are absent in this environment. The current desktop must
not be used as a benchmark display because that would replace or cover the
user's live session.

The environment versions found locally are GTK4 4.24.1, WebKitGTK 2.54.1
(`webkit2gtk-4.1`), Qt Quick 6.12.0, SDL2 2.32.74, Cairo 1.18.6, and Pango
1.58.2. These are availability facts, not resource measurements.

For scale, the built executables are 96 KB (`simple-desktop`), 44 KB
(`simple-wm`), and 20 KB (`webkit-shell`). Summing the direct shared-library
files reported by `ldd` on this host gives about 9.4 MB for the GTK4 shell,
3.7 MB for the WM, and 16 MB for the WebKit host. This is a local on-disk
link-footprint estimate only: it excludes transitive/plugin assets and does
not predict mapped PSS, WebKit child-process memory, package installation size,
or the target device's behavior. A numeric RAM/CPU budget should be set from
the unavailable isolated runtime benchmark, not inferred from these file sizes.

## Options

| Renderer | UI authoring | Runtime/dependency cost | X11 fit | Assessment |
| --- | --- | --- | --- | --- |
| GTK4 (current) | Native widgets, GTK CSS subset, C | Lowest incremental cost; one shell process plus the WM | Direct and already working | Best near-term choice. Improve CSS/theme structure before replacing it. |
| WebKitGTK + HTML/CSS/JS | Full browser layout, responsive CSS, reusable web components and animation | Highest option here: WebKit, JavaScriptCore, Soup and GTK3/GTK4 integration; web content runs in a separate process | GTK3 `webkit2gtk-4.1` works on X11; the installed API is not the GTK4 `webkitgtk-6.0` API | Best design freedom. Prototype is worth keeping, but production adoption depends on measured PSS, startup, and input latency. |
| Qt Quick / QML | Declarative scene graph, states, transitions, reusable QML components | Medium to high: Qt Core/Gui/QML/Quick, platform plugins, and often Controls modules; usually one application process with renderer threads | Qt's X11 platform support is available, subject to installed platform plugins | Good polished UI option, but not CSS and a second large UI ecosystem. Choose only if QML is preferred over web standards. |
| SDL2 custom renderer | Low-level 2D primitives/textures; all widgets/layout/accessibility are custom | Low runtime footprint; SDL2 plus a text/font stack | SDL X11 backend is mature | Small and responsive, but a custom widget system duplicates focus, text entry, scaling, accessibility, and layout work. Poor fit for rapid CSS-driven design. |
| Xlib + Cairo + Pango | C drawing, vector graphics, shaped text; custom widgets/layout | Very low incremental cost; Cairo/Pango are already present | Direct X11 surfaces and events | Strong minimal option for a restrained panel, but animations and reusable rich components are manual. The WM already uses Xlib/Xft for its own surfaces. |
| FLTK | Native C++ widgets and custom drawing | Low | X11 supported | Lightweight alternative for conventional dialogs, but no modern CSS model and less suited to the requested compositional UI. |
| EFL / Elementary | C toolkit with touch-oriented widgets and animations | Low to medium, depending on enabled EFL modules | X11 is supported | Worth a later comparison if native touch-first controls become a goal; it does not meet the HTML/CSS requirement. |

WebKit's public `webkit2gtk-4.1` API documents GTK 3, GObject, GIO, and Soup 3
dependencies. Qt's scene graph and SDL's renderer provide powerful drawing,
but neither supplies browser-grade CSS. Cairo explicitly supports Xlib/XCB
surfaces and vector drawing. FLTK offers traditional widgets, not a CSS layer.

References:

- [WebKitGTK API reference](https://webkitgtk.org/reference/webkit2gtk/stable/)
- [Qt Quick documentation](https://doc.qt.io/qt-6/qtquick-index.html)
- [SDL2 rendering API](https://wiki.libsdl.org/SDL2/CategoryRender)
- [Cairo](https://www.cairographics.org/)
- [FLTK programming manual](https://www.fltk.org/doc-1.4/index.html)

## Prototype And Measurements

The prototype in `prototypes/webkitgtk/` has a panel, filterable application
launcher, and tabbed settings window. Its buttons do not invoke programs or
shell commands; the native host loads local files only. It intentionally does
not integrate with or replace `simple-wm`.

`prototypes/webkitgtk/benchmark.sh` runs both renderers inside Xephyr at
1280x800 and records time-to-first-window, one keyboard-to-launcher response,
plus five-second aggregate process-tree PSS and idle CPU. Run it with the build
and X11 automation prerequisites listed in its README. Startup figures include
mapping the first window. Input latency includes xdotool dispatch and is an
indicative single sample, not a percentile. PSS is used where
`/proc/<pid>/smaps_rollup` is readable; RSS is the fallback.

| Measurement | GTK4 shell + WM | WebKitGTK + WM |
| --- | --- | --- |
| Startup to first window | Not measured: no isolated X server available | Not measured: no isolated X server available |
| Launcher open after keyboard input | Not measured: no isolated X server available | Not measured: no isolated X server available |
| Idle memory (process tree) | Not measured | Not measured |
| Idle CPU (five seconds) | Not measured | Not measured |
| Interaction responsiveness | Not measured; requires repeatable X11 input runs | Not measured; requires repeatable X11 input runs |

The prototype compile is not a benchmark. Do not infer low resource use from a
successful build. Expect WebKit to cost materially more memory and disk than
the current widget shell; establish actual budgets on the target machine before
any migration decision.

## Recommended Architecture

Keep the X11 engine authoritative for window creation/mapping, focus, pointer
and keyboard input, geometry, monitor topology, and child-process lifecycle.
Treat the visual shell as a client. The current private X11 messages are
documented in `docs/desktop-ipc.md`; they are too narrow for a renderer swap.
Before integrating a new UI, add a versioned, allowlisted IPC API that exposes
desktop-entry IDs and typed window/monitor/settings operations, never arbitrary
shell execution. Keep the existing X11 path available while implementing and
testing one UI surface at a time.

## Low-Risk Migration Plan

1. Keep GTK4 and the C WM as production defaults; fix existing lifecycle and
   persistence defects first.
2. Benchmark the isolated prototype on Xephyr, then on the target X11 hardware,
   recording startup, PSS/RSS, idle CPU, launcher response, and settings input
   latency with identical resolution and WM settings.
3. If WebKit meets an explicit memory/latency budget, prototype one read-only
   panel surface behind the allowlisted IPC. Do not give JavaScript process or
   filesystem command access.
4. Compare the panel's resource and input results against GTK4. Only then
   decide whether launcher/settings should follow. Preserve GTK4 as a fallback
   until the complete workflow is validated.