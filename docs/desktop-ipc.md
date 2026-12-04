# Desktop Engine IPC

`simple-wm` remains the X11 owner for window mapping, framing, focus, input,
geometry, and monitor layout. `simple-desktop` is currently a separate visual
shell process. This note records the existing narrow X11 handoff and the
boundary required before adding another renderer.

## Existing Messages

The shell claims the X11 selection `_FIELD_DESKTOP_COMMAND_OWNER` using a
private 1x1 command window. The WM looks up that owner and sends a
`ClientMessage` with message type `_FIELD_DESKTOP_COMMAND`, format 32, and
`data.l[0] = 1` to request that the shell open its application launcher.

The shell publishes `_FIELD_DESKTOP_FEATURES` on the root window as a
`CARDINAL`. Bit 0 indicates whether the WM should show its taskbar. The WM
listens for root `PropertyNotify` and relayouts clients when that bit changes.

These are private, same-display X11 messages; they are not a general command
channel. The HTML prototype has no connection to this protocol and cannot
launch processes.

## Required Renderer Boundary

Any production UI replacement must use a versioned, allowlisted engine API.
Requests should identify operations and typed values, never carry shell text or
arbitrary executable paths. Suitable operations include reading monitor and
window state, requesting launcher/settings visibility, launching a registered
desktop-entry ID, and applying validated geometry or preference changes.
Responses should include a protocol version and structured success/error
results. The engine must validate every request and remain authoritative for
window focus, placement, monitor topology, and child-process tracking.

The current app launcher still starts applications from `simple-desktop`; moving
launch ownership into `simple-wm` is a separate architecture change and is not
part of the renderer prototype. Keep that boundary explicit until a versioned
IPC design is implemented and tested.