# Win7Nux

[![Türkçe](https://img.shields.io/badge/T%C3%BCrk%C3%A7e-c62828?style=for-the-badge)](README.tr.md)

**Bring the Windows 7 desktop to CachyOS or Arch Linux with KDE Plasma 6 in one command.**

Win7Nux installs [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma) by wackyideas and the
AeroShell team, configures every part of it for you and keeps it working across system updates.

<img src="screenshots/desktop-taskmgr.png" alt="Win7Nux desktop with Task Manager" width="820">

| Task Manager · Processes | Task Manager · Performance |
| --- | --- |
| <img src="screenshots/taskmgr-processes.png" alt="Task Manager, Processes tab" width="400"> | <img src="screenshots/taskmgr-performance.png" alt="Task Manager, Performance tab" width="400"> |

**Explorer: Computer**

<img src="screenshots/explorer-computer.png" alt="Explorer, Computer window" width="820">

---

## Install

Open a terminal and paste (works in fish, bash and zsh):

```sh
curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash
```

The installer asks for your `sudo` password once and includes Run7, Explorer, Task Manager and
the desktop gadgets. On a native Arch or CachyOS install, reboot and open the Windows 7 session.
On Arch in WSL with an existing Plasma or Aero session, the same command refreshes Run7 and the
gadgets and Win7Nux Control Center. On an existing native Plasma desktop, `win7nux update --addons` applies those updates.

To publish a Windows checkout to GitHub and sync it to your own Arch environment, run
`.\tools\sync-wsl.ps1` from the Win7Nux directory in PowerShell. The script defaults to
the `Arch` distribution and the `chun` account.

Requirements: CachyOS or another Arch-based system, KDE Plasma 6.6 or newer, x86_64, 4 GB free under
`/var`, internet.
The installer checks your package repositories for optional packages first. It uses `paru` or
Arch's `makepkg` if a package comes from the AUR.

## What you get

- **AeroThemePlasma**, built from source: Aero glass, the Windows 7 taskbar and Start menu, window
  frames, Aero Peek, Aero Snap, Flip 3D, Windows 7 sounds, icons and cursors.
- **[Run7](components/run7/README.md):** open with Alt+Space to search apps and files, calculate or
  open the optional Gemini tab. Setup builds it from the sources in this repository.
- **Login screen.** Setup uses your current display manager. Pass `--sddm` to choose the Windows 7
  style SDDM screen.
- **Boot screen:** the Windows 7 boot animation ([PlymouthVista](https://github.com/furkrn/PlymouthVista))
  if Plymouth is installed. Without Plymouth the boot setup is left alone.
- **Segoe UI:** copied read-only from a Windows partition on the computer, or, without Windows, taken
  from Microsoft's Windows 11 evaluation image (AUR `ttf-ms-win11-auto`). This repository contains no
  Microsoft files.
- **GTK apps:** the [Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better) theme.
- **Web browser.** Pass `--waterfox` to install and select [Waterfox](https://www.waterfox.com)
  (AUR `waterfox-bin`) with the old Chrome look inside a Windows 7 Aero frame.
  [Geckium](https://github.com/Neo-Kitchenfox/Geckium) (MPL-2.0) with
  [Aero UserChrome](https://gitgud.io/souris/aero-userchrome) (Souris, MPL-2.0). Links and the
  Start menu's Internet item open in Waterfox; uninstalling brings your previous browser back. The
  look goes into the default Waterfox profile (without one, Waterfox is started once without a
  window to make it); the files are downloaded from those pages at install time (Aero UserChrome's
  pictures come from Windows 7, so they are not in this repository). Waterfox's own style is turned
  off and the classic sidebar replaces the new one. The glass of the frame is drawn by
  AeroThemePlasma's Aero Glass Blur effect. Geckium's loader goes into `/opt/waterfox` and, only
  for profiles that contain Geckium's `chrome/utils`, runs the scripts in that profile's `chrome`
  folder with the browser's full privileges; other profiles are not affected. While Waterfox runs
  it is skipped: close it, then run `win7nux waterfox`; `win7nux waterfox --undo` takes it out
  again. A browser theme paints over the frame: pick "System theme — auto" in Add-ons > Themes for
  the Aero look. An installed Firefox is left alone.
- **Task Manager:** a copy of the Windows 7 Task Manager,
  [TuxManager7](https://github.com/BuggingDev/TuxManager7) (a fork of Tux Manager): the same six tabs,
  menus, columns and green graphs. Ctrl+Shift+Esc, the right-click menus of the taskbar and the Start
  button, and the Ctrl+Alt+Del screen open it. Ctrl+Shift+L switches it to the layout of the
  Windows 11 Task Manager in the same Windows 7 look, and View > App Theme gives both layouts a dark
  theme. Built from source; every detail has a
  [source](https://github.com/BuggingDev/TuxManager7/blob/master/docs/windows7.md).
- **Explorer (Computer window):** a copy of Windows 7's Explorer,
  [Linux Explorer](https://github.com/BuggingDev/linux-explorer) (a fork of actuallyaridan's
  linux-explorer). The Computer page shows the drives in Windows 7's groups, with its capacity bars and
  size format. The details pane shows the Workgroup, Processor and Memory. The navigation pane has
  Favorites, Libraries, Computer and Network. Like Windows 10 and 11's Quick access, Favorites lists
  the pinned folders, which have Windows 7's jump list pin, and then the folders used most, which
  appear on their own. Windows 11's tabs are under the address bar in the Windows 7 look: Ctrl+T,
  Ctrl+W and Ctrl+Tab work, and a middle click opens a folder in a background tab. Win+E and Computer
  in the Start menu open it. Folders open in it, and so do other programs' requests to show a folder.
  It replaces Dolphin: the installer removes Dolphin unless you pass `--keep-dolphin`. The Control
  Panel is part of it. Built from source; every detail has a
  [source](https://github.com/BuggingDev/linux-explorer/blob/win7/docs/windows7.md).
- **Taskbar menu:** right-clicking a taskbar button opens the Windows 7 jump list, as plain as Windows
  11's: Tasks (the app's own actions), the app's name, Pin to/Unpin from taskbar, End task (ends the
  app with its helper processes) and Close window.
- **Middle click** immediately ends a single native Wayland app marked unresponsive by KWin.
  A responsive window sharing its process blocks forced termination. Groups and other tasks
  follow the SevenTasks setting (new instance by default). Unsaved changes can be lost.
- **Volume:** clicking the volume icon on the taskbar lists every application with its own slider, as
  Windows 11 does, drawn with Windows 7's slider, level meter and mute buttons. The sections are named
  as in Windows 7's Volume Mixer: Device, Applications, System Sounds. There are no microphone
  controls. The flyout is the mixer: as in Windows, an application that has played sound once stays
  listed while it is open, silent or not, and goes when it quits. Each application is one row (its
  tabs, helper processes and flatpak name are merged). A volume or mute set while an application is
  silent applies to its next sound.
- **Desktop gadgets:** Windows 7 style Clock, Calendar, CPU Meter and Media Player (Plasma widgets
  with Win7Nux's own artwork). On hover a strip at the right edge offers close, size, options and a
  drag grip; the right-click menu has Move, Size, Opacity and Close gadget. A gadget is moved by
  dragging it anywhere, its buttons included. Personalize has a Desktop Gadgets page: double-click a
  gadget there to add it to the top right of the screen, and set the size, opacity and options of
  those on the desktop. The Media Player shows what any MPRIS player plays (music players,
  browsers) in an Aero card with album art, playback controls and a seek bar. Resize the card or
  choose Small, Medium or Large in Personalize. The lyrics pane follows the current line and lights
  up individual words when LRCLIB supplies their timestamps. Scroll the lyrics, click a timed line
  to seek when the player supports it, or use Follow playback to return to the current line.
  Lyrics lookup sends the title, artist, album and duration to LRCLIB (lrclib.net) and can be turned
  off in the gadget's options.
  Options > Appearance has color presets with a preview, album cover sizes and track text
  alignment. The Lyrics page sets the lyrics pane height.
  [Build a widget from the Win7Nux starter](docs/widgets.md#write-a-widget).
- **Win+Z** or the split-window button beside the tray opens five layouts.
  Select a layout with 1–5, adjust the divider and pick the other windows
  from previews. Esc cancels before placement. Resize a shared edge to
  adjust the group. A single task's menu can restore its group.
  To place just the front window, choose a numbered zone in the dropdown.
  Reopen the picker on the same screen and desktop to restore a group,
  including minimized windows. Groups expire when a member closes or you sign out.
- **Keyboard shortcuts:** Windows 7's. Win+Up maximizes, Win+Down restores or minimizes, Win+Shift+Up
  stretches the window to the screen's height, Win+Shift+Left/Right moves it to the other monitor.
  Win+M minimizes all windows (Win+Shift+M brings them back), Win+D shows the desktop, Win+Home (Aero
  Shake) minimizes all but the active window. Win+Space peeks at the desktop; KWin does not see the
  key being released, so pressing it again ends the peek. Win+E Computer, Win+R Run, Win+F Start menu
  search, Win+Pause System, Win+U accessibility settings, Win+P display switching, Win+Esc leaves the
  magnifier. Win+Shift (both pressed and let go) opens the Command Prompt: with Explorer focused, in the
  selected folder, the selected file's folder or the folder the window shows; otherwise in the home
  folder. Virtual desktops work as in Windows 10: Ctrl+Win+D adds a desktop and goes to it,
  Ctrl+Win+Left/Right go to the one next to it (stopping at the first and the last), Ctrl+Win+F4
  closes the one you are on and moves its windows to the one on its left. With more than one desktop,
  the taskbar shows a small dot per desktop left of the notification area, yours filled.
  They are all in one table in `lib/shortcuts.sh`.
- **Run:** Explorer's `explorer --run` box opens above the Start button. It opens the program, folder,
  file or web address typed in, knows the short names `cmd`, `control`, `taskmgr` and `notepad`, and
  keeps a history.
- **Start menu right-click:** right-clicking a program shows the Windows 7 menu: Pin to Start Menu,
  Run as administrator (pkexec), Open file location, Pin to Taskbar, Uninstall (Programs and
  Features). The same in the pinned list, recent programs, All Programs and search.
- **Details:** a cmd-style *Command Prompt* (`C:\Windows\system32\cmd.exe`), the Recycle Bin on the
  desktop, the Windows key opens the Start menu, Games in the Start menu, Win+Tab = Flip 3D,
  Alt+Tab = Aero thumbnails, Windows 7 animation speed. If your account has no picture it gets one, as
  in Windows 7 (Plasma's sunflower avatar). Developer tools that other packages pull in (Qt Designer,
  CMake GUI and the like) stay out of the Start menu and its search.

## Desktop profiles

The **Daily** profile enables file content indexing. **Light** disables Baloo indexing and the
Discover notifier at the next login.

Open **Explorer → Control Panel → System and Security → Win7Nux** or launch **Win7Nux** from Start.
Gadget backups restore settings into existing gadgets of the same type, matched by instance order.

Press **F5** to refresh the maintenance window or **Copy status** to copy the report.
In the gadget gallery, **Ctrl+F** selects the search text, **Page Up** and **Page Down**
switch pages, and **Home** and **End** select the first and last gadgets.

## Games

`win7nux game on` is this session's maximum-performance plan: it sets the CPU governor and energy
preference to performance (through power-profiles-daemon when present, otherwise directly) and drops
swappiness, saving what was there before; `win7nux game off` puts it all back. `win7nux game status`
shows the current values, and `win7nux game install` installs GameMode and the persistent
tunings (installed with Win7Nux itself): a higher `vm.max_map_count`, `vm.page-cluster=0` and raised
file limits in `/etc/sysctl.d` and `/etc/security/limits.d`, plus a system `/etc/gamemode.ini`
(performance governor, renice, IO priority, split-lock mitigation off while a game runs).

In Steam, launch games with `gamemoderun %command%` — GameMode applies its optimizations only while
the game runs and restores the system afterwards. MangoHud is optional (`sudo pacman -S mangohud`);
with it installed, `mangohud gamemoderun %command%` adds the overlay.
Several games at once is fine; GameMode counts them. Nothing here overclocks the GPU.

You do not have to set launch options at all: `win7nux game install` also enables a small watcher
service that notices Steam and Proton games as they start and registers them with GameMode, then
unregisters them when they exit (`win7nux game auto off` stops the watcher). The session environment
is sized once at install — large shader caches that drivers stop pruning, `PROTON_USE_NTSYNC=1` —
and the `ntsync` kernel module is loaded at boot where the kernel has it (6.14+).

Full screen games may tear (lowest latency, VRR friendly). The Aero effects only work on desktop
windows.

## Updates take care of themselves

- After a KDE or Qt upgrade, pacman finishes and queues the Aero rebuild. Select **Plasma**
  at login while a compatible Aero build is pending. The maintenance timer retries that build.
- A Qt-only upgrade also restores the distribution's Plasma files for the installed package
  version. Reinstalling the same package versions can restore the cached Aero build.
- `win7nux rollback` restores the previous Aero build if it matches the installed KDE and Qt versions.
  WSL and `--addons` restore the previous Run7 and gadget packages.
- On a managed headless WSL installation, the next RDP session starts stock Plasma with its own
  desktop settings while Aero is pending. Check readiness with `win7nux status`.

## Commands

| Command | What it does |
| --- | --- |
| `win7nux status` | versions and the last build result |
| `win7nux repair` | writes the Windows 7 settings again |
| `win7nux rebuild` | rebuilds AeroThemePlasma from the latest sources |
| `win7nux update` | updates Win7Nux and AeroThemePlasma |
| `win7nux update --addons` | updates Run7 and the desktop gadgets |
| `win7nux fonts [DIR]` | installs Segoe UI from a folder or a Windows partition |
| `win7nux waterfox` | puts Waterfox in the Aero frame with the old Chrome look (Geckium) |
| `win7nux waterfox --undo` | takes Waterfox out of the Aero frame (`repair` and `update` leave it out) |
| `win7nux rollback [--addons]` | restores the previous compatible Aero build or addon packages |
| `win7nux mpv import [FILE]` | Imports classic WMP controls from a local Windows resource file. Use `win7nux mpv off` to disable the theme. |
| `win7nux daily` | Checks everyday apps, file associations and disk space. Use `win7nux daily install files media desktop` for the core applications. |
| `win7nux profile daily\|light` | applies the Daily or Light profile |
| `win7nux game [on\|off\|status\|install]` | maximum-performance game mode for this session; `install` adds GameMode (MangoHud is optional) |
| `win7nux widgets export\|import FILE` | saves or applies Win7Nux gadget settings |
| `win7nux uninstall` | removes everything and restores your previous settings |

Installer options include `--sddm`, `--waterfox`, `--profile=light`, `--no-plymouth`,
`--no-gtk`, `--no-ms-fonts`, `--addons` and `--reboot`.

`curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash -s -- --no-plymouth`

See [release verification](docs/release-checks.md) for automated and hardware checks.

## Uninstall

```sh
win7nux uninstall
```

Your previous KDE/GTK settings (`~/.local/state/win7nux/backup-original`), login manager, login screen
theme and boot screen come back. If the installer removed Dolphin, it is installed again. Copied
Windows fonts stay in `/usr/local/share/fonts/win7nux`.

---

## How it works

| Piece | Where |
| --- | --- |
| Sources, builds, staging | `/var/lib/win7nux` (root only) |
| Build log | `/var/log/win7nux/build.log` |
| Scripts | `/usr/local/lib/win7nux`, command `/usr/local/bin/win7nux` |
| pacman hooks | `/etc/pacman.d/hooks/10-win7nux-guard.hook`, `80-win7nux-hidden-apps.hook`, `90-win7nux-rebuild.hook` |
| Hidden developer tools | copies of their menu entries with `NoDisplay=true` in `/usr/local/share/applications` (list: `config/hidden-apps.txt`) |
| Retry timer | `win7nux-heal.timer` (does nothing unless a rebuild is pending) |
| Task Manager | `/usr/local/bin/taskmgr` (TuxManager7), settings in `~/.config/TuxManager7` |
| Run7 | `/usr/local/bin/run7`, starts via `/etc/xdg/autostart/run7.desktop` |
| Explorer | `/usr/local/bin/explorer` (Linux Explorer fork), its library `/usr/lib/libAeroQt.so*` (libAeroQt) |

Every AeroThemePlasma component is compiled into a staging directory and copied into `/` with rsync,
which replaces files by renaming, so a running KWin or Plasma never sees a half-written library.
AeroThemePlasma replaces the files of the `libplasma` package; the hook puts them back after every
`libplasma` update, and `win7nux uninstall` reinstalls the stock package.

On top of upstream, Win7Nux changes two files of the Seven Start menu in its staging copy: it declares
itself an application launcher (so Plasma's Windows key shortcut opens it) and shows Games in the right
column, as Windows 7 Ultimate does. Its "Task Manager" entries (Start button, taskbar, Ctrl+Alt+Del)
start TuxManager7 instead of ksysguard, which Plasma 6 no longer has. Its "Computer" entry opens
Explorer on the Computer page instead of the file manager at `/`. The patches in `config/sevenstart`
are applied to it as well: the recent programs list shows each program once and leaves pinned
programs out, as Windows 7 does. Each run patches the upstream files again, so a changed patch
replaces the old one, and a patch that no longer fits is skipped and logged.

The desktop's settings (Personalize) get a Desktop Gadgets page (`config/desktopcontainment`): its
patch adds the category to the desktop applet in the staging copy, and the page is copied there on
every run. If the patch no longer fits, Personalize stays as it was and the build log says so.

The volume flyout is Win7Nux's own (`config/volume`), put into AeroThemePlasma's Sound Mixer applet in
place of its flyout. It uses the applet's Windows 7 artwork, plasma-pa and Plasma's task manager
model. PipeWire keeps a stream only while it plays and pipewire-pulse lists only the event sounds as
remembered, so the flyout remembers each application it has seen play (names, icon, volume, mute) in
`~/.config/win7nux-volumerc` and lists it while the task manager shows a window of it. The system
tray, patched in its staging copy, draws no "Mixer" link and no pin under this flyout. The Volume
Mixer window loses its microphone column, as Windows 7's has none. If a new
AeroThemePlasma changes the applet so that the patch no longer fits, its own flyout stays and the
build log says so.

TuxManager7 is built the same way, with qmake, into `/usr/local/bin/taskmgr`, with its menu entry and
the Ctrl+Shift+Esc shortcut. It only links Qt, so it keeps working across KDE updates; if it cannot be
built, the desktop is still installed and the retry timer builds it later.

libAeroQt and Explorer are built after it with CMake: libAeroQt into `/usr`, because Arch's loader does
not search `/usr/local/lib`, and Explorer into `/usr/local`. Win7Nux makes Explorer the program that
opens folders and gives it Win+E. Explorer's D-Bus service for `org.freedesktop.FileManager1` (the
"Open containing folder" of other programs) is in `/usr/local/share/dbus-1/services`. That folder
comes before Dolphin's on the bus's search path. Once Explorer runs, the installer removes Dolphin and
its plugins with `pacman -Rn`, which leaves their dependencies alone, because Explorer is not a pacman
package and pacman would count the KDE libraries it uses as orphans. The removed packages are listed in
`/var/lib/win7nux/state/dolphin-removed` for uninstall. If another package needs Dolphin, it stays,
hidden from the Start menu. Like
TuxManager7, these are programs the desktop works without: if they cannot be built, the retry timer
builds them later.

## Credits

- [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma): wackyideas and the AeroShell
  contributors. All of the Windows 7 look comes from their work.
- [PlymouthVista](https://github.com/furkrn/PlymouthVista): furkrn
- [Tux Manager](https://github.com/benapetr/TuxManager): Petr Bena and contributors (GPL-3.0-or-later),
  the base of [TuxManager7](https://github.com/BuggingDev/TuxManager7)
- [linux-explorer](https://github.com/actuallyaridan/linux-explorer): actuallyaridan (GPL-3.0), the base
  of the [Linux Explorer fork](https://github.com/BuggingDev/linux-explorer)
- [libAeroQt](https://gitgud.io/atmk/libaero-qt): atmk (AGPL-3.0)
- [Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better): Gamer95875
- [Selawik](https://github.com/microsoft/Selawik): Microsoft (SIL OFL), fallback when Segoe UI is missing

Win7Nux is not affiliated with or endorsed by Microsoft. Windows and Windows 7 are trademarks of
Microsoft Corporation.
