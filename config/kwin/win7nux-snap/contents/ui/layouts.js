// SPDX-License-Identifier: MIT
// Fractions of the usable output, expressed as left, top, right, bottom.
var layouts = [
    [[0,0,.5,1], [.5,0,1,1]],
    [[0,0,2/3,1], [2/3,0,1,1]],
    [[0,0,1/3,1], [1/3,0,2/3,1], [2/3,0,1,1]],
    [[0,0,.5,1], [.5,0,1,.5], [.5,.5,1,1]],
    [[0,0,.5,.5], [.5,0,1,.5], [0,.5,.5,1], [.5,.5,1,1]]
]

function rect(area, zone) {
    var x = Math.round(area.width * zone[0])
    var y = Math.round(area.height * zone[1])
    return { x: area.x + x, y: area.y + y,
             width: Math.round(area.width * zone[2]) - x,
             height: Math.round(area.height * zone[3]) - y }
}

function eligible(w, desktop, activity) {
    return w && w.normalWindow && !w.skipTaskbar && (w.resizeable || w.resizable) && (w.moveable || w.movable) &&
        !w.fullScreen && !w.transient && !w.move && !w.resize &&
        (!w.desktops.length || w.desktops.includes(desktop)) &&
        (!w.activities.length || w.activities.includes(activity))
}

function fits(windows, layout, area) {
    return windows.length >= layout.length && layout.every(function(zone, i) {
        var r = rect(area, zone)
        var w = windows[i]
        return w && (!w.minSize || (r.width >= w.minSize.width && r.height >= w.minSize.height)) &&
            (!w.maxSize || (r.width <= w.maxSize.width && r.height <= w.maxSize.height))
    })
}

function remember(groups, members, layout) {
    // A window belongs to one group. Keep independent groups intact.
    return [{members: members, layout: layout}].concat(groups.filter(function(g) {
        return !g.members.some(function(w) { return members.includes(w) })
    }))
}

// Move all sides sharing the same normalized divider, including T junctions.
function divided(layout, axis, oldEdge, newEdge) {
    if (!(oldEdge > 0 && oldEdge < 1 && newEdge > 0 && newEdge < 1))
        return layout
    const next = layout.map(zone => zone.map((value, i) =>
        i % 2 === axis && value === oldEdge ? newEdge : value))
    return next.every(r => r[2] > r[0] && r[3] > r[1]) ? next : layout
}
