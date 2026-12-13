// SPDX-License-Identifier: MIT
// Run with node tests/snap.js. Exercise the same layout and picker functions KWin loads.
const fs = require("node:fs")
const path = require("node:path")
const vm = require("node:vm")
const assert = require("node:assert/strict")
const dir = path.join(__dirname, "../config/kwin/win7nux-snap/contents/ui")
const Snap = {}
vm.runInNewContext(fs.readFileSync(path.join(dir, "layouts.js"), "utf8"), Snap)
assert.equal(Snap.layouts.length, 5)
for (const [width, height] of [[1920,1040], [1365,729], [2560,1399]]) {
    const area = {x: -width, y: 29, width, height}
    for (const layout of Snap.layouts) {
        const tiles = layout.map(zone => Snap.rect(area, zone))
        let pixels = 0
        tiles.forEach((r, i) => {
            assert(r.x >= area.x && r.x + r.width <= 0)
            assert(r.y >= area.y && r.y + r.height <= area.y + height)
            for (const other of tiles.slice(0, i))
                assert(r.x >= other.x + other.width || other.x >= r.x + r.width ||
                       r.y >= other.y + other.height || other.y >= r.y + r.height)
            pixels += r.width * r.height
        })
        assert.equal(pixels, width * height)
    }
}

const qml = fs.readFileSync(path.join(dir, "main.qml"), "utf8")
const workspace = {
    PlacementArea: 1, currentDesktop: 1, currentActivity: "main", activeScreen: 1,
    clientArea: () => ({x: 0, y: 0, width: 1200, height: 760}),
    stackingOrder: []
}
const context = {
    WM: {Workspace: workspace}, Snap,
    Qt: {rect: (x,y,width,height) => ({x,y,width,height})},
    divider: {}, get remaining() { return this.candidates.filter(w => !this.selected.includes(w)) },
    width: 530, height: 204, groups: [], visible: false, mode: {currentIndex: 0},
    show() { context.visible = true }, hide() { context.visible = false },
    requestActivate() {}, body: {forceActiveFocus() {}}
}
context.picker = context
vm.runInNewContext(qml.match(/^    function \w+\(.*\) \{[\s\S]*?^    \}/gm).join("\n") +
    "\n" + qml.match(/function onWindowRemoved\(w\) \{[\s\S]*?^        \}/m)[0], context)
const win = () => ({normalWindow: true, output: 1, moveable: true, resizeable: true,
    desktops: [1], activities: [], maximizeMode: 0})
const [a,b,c,d] = Array.from({length: 4}, win)
workspace.stackingOrder = [d,c,b,a, {...win(),output:2}, {...win(),desktops:[2]}, {...win(),fullScreen:true}]
context.toggle()
assert.equal(context.candidates.length, 4)
assert.equal(context.candidates[0], a)
assert(!Snap.fits([a], Snap.layouts[0], context.area))
assert(!Snap.fits([a,{minSize:{width: 800,height: 20}}], Snap.layouts[0], context.area))
context.arrange(context.candidates, Snap.layouts[0])
assert.equal(a.frameGeometry.width, 600)
assert.equal(b.frameGeometry.x, 600)
assert.equal(workspace.activeWindow, a)
context.arrange([c,d], Snap.layouts[1])
assert.equal(context.groups.length, 2)
a.minimized = b.minimized = true
a.frameGeometry = null
context.toggle()
assert.equal(context.available.length, 2)
const group = context.available[1]
context.arrange(group.members, group.layout)
assert(!a.minimized && !b.minimized)
assert.equal(a.frameGeometry.width, 600)
context.onWindowRemoved(a)
assert.equal(context.groups.length, 1)
context.arrange([b,c], Snap.layouts[0])
assert.equal(context.groups.length, 1)
workspace.stackingOrder = [d]
context.toggle()
assert.equal(context.mode.currentIndex, 1)
context.mode.currentIndex = 2
context.arrange([d], context.chosen(Snap.layouts[0]))
assert.equal(d.frameGeometry.x, 600)
assert.equal(context.groups.length, 1)
// The first choice only stages a layout. Cancel must leave all windows untouched.
workspace.stackingOrder = [d,c,b,a]
context.toggle()
const initial = a.frameGeometry
context.begin(Snap.layouts[4])
context.choose(c)
assert.equal(context.selected.length, 2)
context.hide()
context.toggle()
assert.equal(context.pending.length, 0)
assert.equal(a.frameGeometry, initial)
context.begin(Snap.layouts[0])
context.choose(a)
assert.equal(context.selected.length, 1)
context.choose(d)
assert.equal(context.groups[0].members[1], d)
const before = a.frameGeometry
a.frameGeometry = {...before, width: 720}
context.resizeGroup(a, before)
assert.equal(d.frameGeometry.x, 720)
assert.equal(d.frameGeometry.width, 480)
d.minimized = true
context.restoreActive()
assert.equal(d.minimized, false)
assert.equal(d.frameGeometry.x, 720)
const split = Snap.divided(Snap.layouts[4], 1, .5, .6)
assert.deepEqual(Array.from(split, r => r[1]), [0,0,.6,.6])
assert.equal(Snap.divided(split, 1, .6, 1), split)
console.log("Snap layouts, staged choices, shared edges and recovery OK")
