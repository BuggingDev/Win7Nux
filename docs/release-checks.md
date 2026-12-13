# Release verification

Run `bash tests/release.sh` on Arch, CachyOS or Arch WSL with the build dependencies in the
[Release checks workflow](../.github/workflows/release-checks.yml). The workflow runs on pushes
and pull requests.

- Run7 tests use a temporary home and cover focused folders, batch counts, cancel, conflicts and
  undo. A private D-Bus session exercises KRunner discovery, cancellation and result delivery.
- Native update and rollback tests use local Plasma package and SDDM fixtures. They check the
  nonblocking hook, preservation of a manually selected session and ABI compatibility checks.
  The fixtures also cover a Qt-only upgrade, an interrupted transaction, a reinstall of the
  same version and restoration from the pacman package cache.
- The Qt tests compile the control center and run Start menu filtering, volume mixer, Media Player
  lyrics and style fixtures on QV4. For the Start menu and mixer alone, run `node tests/desktop.js`
  from the repository root.

## Run7 timings

Start the first Run7 process in a test Wayland session with `G_MESSAGES_DEBUG=run7 run7 --background`.
Wait for the preload message, open with Alt+Space, search and dismiss with Esc. Repeat the same
search with the same applications and shared tabs. Record the first run separately and compare
the median and 95th percentile of subsequent runs at the same scale and refresh rate.

- `open` measures from the launcher's show request through its first Wayland buffer commit.
  Keyboard delivery, compositor presentation and display scanout are outside this interval.
- `search` includes local matching and sorting for each query. KRunner results arrive separately.

## Native Arch and CachyOS

Run these checks in a native Plasma session before publishing hardware results.

1. Install with the default options. Select AeroThemePlasma at login, open Explorer and launch
   Win7Nux from System and Security. Confirm the desktop manager and browser selections.
2. Update KDE and Qt, then check the login screen while Aero is pending. Try both Plasma and
   Aero after the rebuild. For a same-ABI Aero update, test `win7nux rollback`.
3. Test suspend and resume, speakers, headphones, microphone, Bluetooth and reconnect after sleep.
4. Share a screen or window through a browser. Test displays with different resolutions or scale
   factors and reconnect an external display. Check the taskbar, dialogs and gadget positions.
5. Try Daily and Light with the same files. Export a Media Player preset, change a setting and
   import the preset. Play, pause and seek through tracks with line and word timing.

WSL covers the running desktop, Run7, gadget configuration and Windows RDP connectivity.
Record native hardware results separately for each tested machine and distro version.
