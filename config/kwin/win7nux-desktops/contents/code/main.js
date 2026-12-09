// SPDX-License-Identifier: MIT
// Win7Nux: Windows 10's virtual desktop keys. Ctrl+Win+Left/Right are KWin's
// own Switch One Desktop actions (lib/shortcuts.sh); KWin has no action to add
// or close a desktop, so this script has them:
//   Ctrl+Win+D   adds a desktop after the last one and goes to it
//   Ctrl+Win+F4  closes the desktop you are on; its windows go to the desktop
//                on its left (from the first one, to the right), as in Windows
"use strict";

function newDesktop() {
    var count = workspace.desktops.length;
    workspace.createDesktop(count, "");
    var all = workspace.desktops;
    if (all.length > count) workspace.currentDesktop = all[all.length - 1];
}

function closeDesktop() {
    var all = workspace.desktops;
    if (all.length < 2) return;
    var closing = workspace.currentDesktop;
    var index = all.indexOf(closing);
    var target = all[index > 0 ? index - 1 : 1];
    workspace.windowList().forEach(function (w) {
        if (w.onAllDesktops || w.desktops.indexOf(closing) < 0) return;
        var rest = w.desktops.filter(function (d) { return d !== closing; });
        w.desktops = rest.length ? rest : [target];
    });
    workspace.currentDesktop = target;
    workspace.removeDesktop(closing);
}

registerShortcut("Win7Nux New Desktop", "New Virtual Desktop (Windows 10)", "Meta+Ctrl+D", newDesktop);
registerShortcut("Win7Nux Close Desktop", "Close Virtual Desktop (Windows 10)", "Meta+Ctrl+F4", closeDesktop);
