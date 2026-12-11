# Release verification

Run `bash tests/release.sh` on Arch, CachyOS or Arch WSL with the build dependencies in the
[Release checks workflow](../.github/workflows/release-checks.yml). The workflow runs on pushes
and pull requests.

- Run7 tests use a temporary home and cover focused folders, batch counts, cancel, conflicts and
  undo. The tests leave the current desktop's D-Bus session alone.
- Native update and rollback tests use local Plasma package and SDDM fixtures. They check the
  nonblocking hook, preservation of a manually selected session and ABI compatibility checks.
  The fixtures also cover a Qt-only upgrade, an interrupted transaction, a reinstall of the
  same version and restoration from the pacman package cache.
- The Qt tests compile the control center and run Media Player lyrics and style fixtures on QV4.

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
