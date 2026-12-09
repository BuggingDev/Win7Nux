// SPDX-License-Identifier: MIT
// Win7Nux: the Windows 7 window shortcuts KWin has no action for. The keys are
// set in lib/shortcuts.sh; the defaults below only apply when nothing is set.
//
// Win+Up / Win+Down follow gcrtnst/kwin-win-max-min (The Unlicense), with the
// tile handling of niposch/kwin-windows-shortcuts (MIT, Copyright (c) 2026
// niposch): a snapped window is a KWin tile, and leaving the tile restores the
// size it had before. Windows 7 has no corner snapping, so Up/Down never tile.
"use strict";

function usable(w) {
    return w && !w.specialWindow && !w.fullScreen && !w.move && !w.resize;
}

function untile(w) {
    var tile = w.tile;
    if (!tile) return false;
    try {
        tile.unmanage(w);
    } catch (e) {
        return false;
    }
    return true;
}

// Win+Up: maximize; a snapped window too. Pressing it again changes nothing
// (KWin's Maximize Window would restore).
function maximize() {
    var w = workspace.activeWindow;
    if (!usable(w) || !w.maximizable) return;
    untile(w);
    w.setMaximize(true, true);
}

// Win+Down: a maximized window is restored, a snapped one goes back to its
// size from before, a restored one is minimized.
function restoreOrMinimize() {
    var w = workspace.activeWindow;
    if (!usable(w)) return;
    if (w.maximizeMode !== 0) {
        w.setMaximize(false, false);
    } else if (w.tile) {
        untile(w);
    } else if (w.minimizable) {
        w.minimized = true;
    }
}

// Win+Shift+Up: stretch the window to the top and bottom of the screen
function maximizeVertically() {
    var w = workspace.activeWindow;
    if (!usable(w) || !w.maximizable) return;
    untile(w);
    w.setMaximize(true, (w.maximizeMode & 2) !== 0);
}

// Win+M minimizes every window; Win+Shift+M brings back the ones it minimized
// (Windows 7's "Undo Minimize All"), the topmost last so it keeps the focus.
var minimizedByWinM = [];

function onThisDesktop(w) {
    return (!w.desktops.length || w.desktops.includes(workspace.currentDesktop)) &&
        (!w.activities.length || w.activities.includes(workspace.currentActivity));
}

function minimizeAll() {
    var list = workspace.stackingOrder.filter(function (w) {
        return w.normalWindow && w.minimizable && !w.minimized && onThisDesktop(w);
    });
    if (list.length === 0) return;
    minimizedByWinM = list;
    list.forEach(function (w) { w.minimized = true; });
}

function undoMinimizeAll() {
    var present = workspace.windowList();
    var list = minimizedByWinM.filter(function (w) { return present.indexOf(w) !== -1; });
    minimizedByWinM = [];
    list.forEach(function (w) { w.minimized = false; });
    if (list.length > 0) workspace.activeWindow = list[list.length - 1];
}

registerShortcut("Win7Nux Maximize", "Maximize Window (Windows 7)", "Meta+Up", maximize);
registerShortcut("Win7Nux Restore or Minimize", "Restore or Minimize Window (Windows 7)", "Meta+Down", restoreOrMinimize);
registerShortcut("Win7Nux Maximize Vertically", "Maximize Window Vertically (Windows 7)", "Meta+Shift+Up", maximizeVertically);
registerShortcut("Win7Nux Minimize All", "Minimize All Windows (Windows 7)", "Meta+M", minimizeAll);
registerShortcut("Win7Nux Undo Minimize All", "Undo Minimize All (Windows 7)", "Meta+Shift+M", undoMinimizeAll);

// Win+R: the Run box (explorer --run, app id explorer-run) opens at the bottom
// left of the screen, just above the Start button, as in Windows 7
function placeRunBox(w) {
    if (!w || w.resourceClass !== "explorer-run" || w.transient) return;
    var area = workspace.clientArea(KWin.PlacementArea, w.output, workspace.currentDesktop);
    var g = w.frameGeometry;
    w.frameGeometry = { x: area.x, y: area.y + area.height - g.height, width: g.width, height: g.height };
}
workspace.windowAdded.connect(placeRunBox);
