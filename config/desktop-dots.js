// Win7Nux: the virtual desktop dots (org.win7nux.desktops) on the taskbar,
// left of the notification area; nothing when a panel has them already.
// Run through plasmashell's evaluateScript (lib/first-login.sh).
var id = "org.win7nux.desktops";
var done = [];
panels().forEach(function (panel) {
    var widgets = panel.widgets();
    if (widgets.some(function (w) { return w.type === id; })) {
        done.push("panel " + panel.id + ": already there");
        return;
    }
    var tray = widgets.filter(function (w) { return /systemtray$/.test(w.type); })[0];
    if (!tray) return;
    // Dropped where the tray starts, the panel puts it before the tray
    var g = tray.geometry;
    var dots = g ? panel.addWidget(id, g.x + 1, g.y + 1) : panel.addWidget(id);
    done.push("tray at " + (g ? g.x + "," + g.y + " " + g.width + "x" + g.height : "?"));
    panel.currentConfigGroup = ["General"];
    var order = String(panel.readConfig("AppletOrder", "")).split(";").filter(function (s) { return s.length > 0; });
    if (order.length === 0) order = widgets.map(function (w) { return String(w.id); });
    order = order.filter(function (s) { return s !== String(dots.id); });
    var at = order.indexOf(String(tray.id));
    order.splice(at < 0 ? order.length : at, 0, String(dots.id));
    panel.writeConfig("AppletOrder", order.join(";"));
    panel.reloadConfig();
    done.push("panel " + panel.id + ": dots " + dots.id + " before tray " + tray.id);
});
print(done.join("\n"));
