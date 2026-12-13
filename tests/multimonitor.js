// SPDX-License-Identifier: MIT
// Run with node tests/multimonitor.js. Two, three and four outputs with
// mixed sizes and orientations: the picker must only ever arrange windows
// on the active output, inside that output's own usable area.
const fs = require("node:fs")
const path = require("node:path")
const vm = require("node:vm")
const assert = require("node:assert/strict")
const dir = path.join(__dirname, "../config/kwin/win7nux-snap/contents/ui")
const Snap = {}
vm.runInNewContext(fs.readFileSync(path.join(dir, "layouts.js"), "utf8"), Snap)

const configs = {
    2: [
        {x: 0, y: 29, width: 1920, height: 1040},
        {x: 1920, y: 29, width: 1080, height: 1891}, // portrait right
    ],
    3: [
        {x: 1080, y: 0, width: 2560, height: 1411},  // centre 1440p, panel top
        {x: 0, y: 29, width: 1080, height: 1891},    // portrait left
        {x: 3640, y: 58, width: 1365, height: 729},  // smaller laptop panel right
    ],
    4: [
        {x: 0, y: 29, width: 1920, height: 1040},
        {x: 1920, y: 29, width: 3440, height: 1411}, // ultrawide top-right
        {x: 0, y: 1069, width: 1920, height: 1040},
        {x: 1920, y: 1440, width: 1280, height: 1007},
    ],
}

// Every layout tiles every usable area exactly: inside it, no overlaps,
// no gaps, and nothing spilling onto a neighbouring output.
for (const areas of Object.values(configs)) {
    for (const area of areas) {
        for (const layout of Snap.layouts) {
            const tiles = layout.map(zone => Snap.rect(area, zone))
            let pixels = 0
            tiles.forEach((r, i) => {
                assert(r.x >= area.x && r.y >= area.y &&
                       r.x + r.width <= area.x + area.width &&
                       r.y + r.height <= area.y + area.height, `tile inside ${JSON.stringify(area)}`)
                for (const other of tiles.slice(0, i))
                    assert(r.x >= other.x + other.width || other.x >= r.x + r.width ||
                           r.y >= other.y + other.height || other.y >= r.y + r.height)
                pixels += r.width * r.height
            })
            assert.equal(pixels, area.width * area.height)
        }
    }
}

const qml = fs.readFileSync(path.join(dir, "main.qml"), "utf8")
for (const [count, areas] of Object.entries(configs)) {
    const n = Number(count)
    const workspace = {
        PlacementArea: 1, currentDesktop: 1, currentActivity: "main", activeScreen: 1,
        clientArea: (kind, output) => areas[output - 1],
        stackingOrder: [],
    }
    const context = {
        WM: {Workspace: workspace}, Snap,
        Qt: {rect: (x, y, width, height) => ({x, y, width, height})},
        divider: {}, get remaining() { return this.candidates.filter(w => !this.selected.includes(w)) },
        width: 530, height: 204, groups: [], visible: false, mode: {currentIndex: 0},
        show() { context.visible = true }, hide() { context.visible = false },
        requestActivate() {}, body: {forceActiveFocus() {}}
    }
    context.picker = context
    vm.runInNewContext(qml.match(/^    function \w+\(.*\) \{[\s\S]*?^    \}/gm).join("\n") +
        "\n" + qml.match(/function onWindowRemoved\(w\) \{[\s\S]*?^        \}/m)[0], context)

    const win = output => ({normalWindow: true, output, moveable: true, resizeable: true,
        desktops: [1], activities: [], maximizeMode: 0, frameGeometry: {x: 0, y: 0, width: 10, height: 10}})
    // Four windows per output, interleaved in stacking order.
    const byOutput = areas.map((_, i) => Array.from({length: 4}, () => win(i + 1)))
    workspace.stackingOrder = byOutput.flat().reverse()

    for (let output = 1; output <= n; output++) {
        workspace.activeScreen = output
        workspace.activeWindow = byOutput[output - 1][0]
        context.toggle()
        assert.equal(context.candidates.length, 4, `${n} outputs: candidates only from output ${output}`)
        assert(context.candidates.every(w => w.output === output))
        const area = areas[output - 1]
        for (const layout of Snap.layouts) {
            const untouched = byOutput.flatMap((ws, i) => i === output - 1 ? [] : ws)
                .map(w => w.frameGeometry)
            context.arrange(context.candidates, layout)
            context.candidates.slice(0, layout.length).forEach((w, i) => {
                const want = Snap.rect(area, layout[i])
                assert.deepEqual({x: w.frameGeometry.x, y: w.frameGeometry.y,
                                  width: w.frameGeometry.width, height: w.frameGeometry.height},
                                 {x: want.x, y: want.y, width: want.width, height: want.height},
                                 `${n} outputs: output ${output} layout tile ${i}`)
            })
            // Windows on other outputs must not move.
            byOutput.flatMap((ws, i) => i === output - 1 ? [] : ws)
                .forEach((w, i) => assert.equal(w.frameGeometry, untouched[i]))
        }
    }

    // A group belongs to its output: it is offered only there, and
    // restoring it from another output does not drag windows across.
    workspace.activeScreen = 1
    context.toggle()
    context.arrange(context.candidates, Snap.layouts[0])
    workspace.activeScreen = 2
    context.toggle()
    assert(context.available.every(g => g.members.every(w => w.output === 2)),
           `${n} outputs: foreign group not offered`)
    assert(context.available.length < context.groups.length)
    const stray = win(2)
    workspace.activeWindow = stray
    const before = {...stray.frameGeometry}
    context.restoreActive()
    assert.deepEqual(stray.frameGeometry, before)
    console.log(`${n} outputs OK`)
}
console.log("Multi-monitor layouts and per-output picker isolation OK")
