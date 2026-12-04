# Field Desktop

Field Desktop is a lightweight Linux desktop environment for X11. Its GTK 4
shell provides the desktop, application launcher, and settings; the separate C
window manager owns floating windows, focus, task switching, and placement.

## Features

- Multi-monitor desktop surfaces, panel, taskbars, and desktop-folder items.
- Searchable application launcher and common application shortcuts.
- Floating window manager with a switcher, mouse move/resize, and keyboard
  controls.
- Appearance, wallpaper, icon theme, desktop, panel, and taskbar settings.
- XDG desktop-entry discovery with localized names and standard `Exec`
  expansion through GIO. `Terminal=true` entries use GIO's terminal-launch
  support; ordinary applications are launched without a shell.

Field Desktop launches installed applications rather than bundling a browser,
file manager, or terminal. The project targets Linux and X11.

## Requirements

Build requirements:

- A C11 compiler and `make`.
- GTK 4.12 or newer with its X11 backend.
- GLib/GIO Unix development files (`gio-unix-2.0`).
- Xlib, XRandR, and Xft development libraries.
- `pkg-config`.

To run a complete session, install an X server and a terminal emulator. A file
manager and browser are optional; installed applications are used when
available.

Example packages:

```sh
# Arch Linux
sudo pacman -S --needed base-devel pkgconf gtk4 libx11 libxrandr libxft \
  xorg-server xorg-xinit xfce4-terminal

# Debian and Ubuntu
sudo apt install build-essential pkg-config libgtk-4-dev libx11-dev \
  libxrandr-dev libxft-dev xserver-xorg xinit xfce4-terminal
```

## Build And Tests

Build from the repository root:

```sh
make
```

This creates `simple-desktop` and `simple-wm`. Run the headless core tests and
the focused application-entry test with:

```sh
make check
make check-applications
```

The Xephyr characterization test additionally requires Xephyr, xdotool,
xdpyinfo, xwininfo, and xterm:

```sh
./tests/characterize.sh --verify
```

Use `make clean` to remove generated binaries and test executables.

## Run

For a complete session from a text console (TTY), log in and run:

```sh
./scripts/run-tty3.sh
```

The script locates the project regardless of the current working directory.
The desktop starts X on a free display when one is not already available, then
starts its custom window manager.

You can also run `./simple-desktop` directly from a TTY. When started inside an
existing graphical session, Field Desktop uses that session's window manager;
it cannot take over a display already managed by another window manager.
Press **Escape** to exit the desktop session.

## Install As A Login Session

Install the binaries and X session entry:

```sh
sudo make install
```

A display manager that reads `/usr/share/xsessions` will then offer **Field
Desktop** in its session chooser. The session uses the display manager's X
display; it does not start a nested X server.

Install paths can be customized with `PREFIX`, `BINDIR`, `XSESSIONDIR`, and
`DESTDIR`, for example:

```sh
make install DESTDIR=/tmp/package-root
```

## Controls

| Action | Control |
| --- | --- |
| Open the application launcher | `Alt+Space` or click **Applications** |
| Filter apps / navigate results / launch | Type / `Up` or `Down` / `Enter` |
| Close the launcher | `Escape` |
| Cycle windows / open the switcher | `Alt+Tab` |
| Cycle backward | `Alt+Shift+Tab` |
| Dismiss the switcher | `Alt+Escape` |
| Close the focused window | `Alt+F4` |
| Move a window | Drag its title bar, or `Alt` + left-drag |
| Resize a window | Drag its bottom/right edge/corner; or `Alt` + right-drag |

## Application Discovery

GIO follows XDG application directories and desktop-file precedence, including
user overrides. It handles localized names, `Hidden`, `NoDisplay`, `OnlyShowIn`,
`NotShowIn`, `TryExec`, and `Exec` field codes. `Terminal=true` metadata is
retained and GIO launches those applications in a supported terminal. The
launcher reads installed application entries; arbitrary executable files on
the desktop are not run directly.

## Settings

Settings include built-in color themes, solid backgrounds, image wallpaper,
installed icon packs, desktop-folder items, panel, and taskbar preferences.
Preferences use `XDG_CONFIG_HOME` (defaulting to `~/.config`) and are written
atomically under `simple-desktop/`.

Each active display gets its own desktop surface, top panel, and taskbar. The
window manager handles window placement, task switching, and taskbar rendering;
the GTK shell owns the desktop, launcher, and settings surfaces.

## Project Layout

```text
.
├── data/                 # X session entry
├── scripts/              # Optional TTY launcher
├── src/
│   ├── shell/            # GTK4 shell and X-session lifecycle
│   ├── applications.c    # GIO desktop-entry discovery and launch
│   ├── desktop_items.c   # Desktop-folder discovery and monitoring
│   ├── user_config.c     # XDG paths and atomic preference writes
│   └── wm.c              # Floating X11 window manager
├── tests/                # Core, application-entry, and X11 tests
├── docs/                 # Engine IPC and rendering investigation
├── prototypes/           # Isolated renderer experiments
├── Makefile
└── LICENSE
```

Application and desktop-item lists are currently capped at 512 and 256 items;
monitor discovery is capped at 16 displays. The application and desktop scans
report when their limits are reached. The WM client registry grows dynamically.

See [the rendering investigation](docs/rendering-investigation.md) for the
isolated WebKitGTK prototype and renderer comparison. The production shell
remains GTK4; the prototype cannot launch applications.

## License

Field Desktop is licensed under the [MIT License](LICENSE).