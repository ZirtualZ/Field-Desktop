# WebKitGTK UI Prototype

This is an isolated HTML/CSS/JavaScript rendering experiment. It does not
replace `simple-desktop` or `simple-wm`, does not launch installed programs,
and exposes no shell-command bridge. Its launcher and settings controls are
visual interaction prototypes only.

The host uses the installed `webkit2gtk-4.1` package, which embeds WebKitGTK
through GTK 3. Build and run it from the repository root:

```sh
make -C prototypes/webkitgtk
./prototypes/webkitgtk/webkit-shell
```

The page and assets are loaded from local files. The prototype is deliberately
separate because this environment does not provide the GTK 4 `webkitgtk-6.0`
API, and adding a second GTK stack to the desktop would need a resource and
packaging review.

For isolated startup, memory, and idle CPU measurements, build both desktop
binaries and run:

```sh
make
make -C prototypes/webkitgtk
sh prototypes/webkitgtk/benchmark.sh
```

The benchmark needs Xephyr, xdotool, and xdpyinfo. Set
`FIELD_BENCHMARK_DISPLAY` if its default nested display is already in use.