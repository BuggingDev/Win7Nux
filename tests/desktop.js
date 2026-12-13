// SPDX-License-Identifier: MIT
// Run the JS methods from the actual plasmoids with small in-memory models.
// Run from the repository root with node tests/desktop.js or via widgets.cpp.
function expect(value, message) {
    if (!value) throw new Error(message);
}

function startMenu(patch) {
    const qml = patch.split(/\r?\n/).filter(line => /^[+ ]/.test(line))
        .map(line => line.slice(1)).join("\n");
    const methods = qml.match(/^            function \w+\(.*\) \{[\s\S]*?^            \}/gm);
    const filter = qml.match(/filterRowCallback: (function[\s\S]*?^            \})/m)[1];
    let reads = 0;
    const model = rows => ({
        rowCount: () => rows.length,
        index: i => i,
        KItemModels: { KRoleNames: { role: name => name } },
        data(i, role) {
            reads++;
            return rows[i][role === "url" ? 1 : 0];
        }
    });
    const pinned = [["preferred://browser", "file:///usr/share/applications/browser.desktop"]];
    const rows = [
        ["applications:browser.desktop"], [], ["one.desktop"],
        ["one.desktop", "file:///usr/share/applications/kde/alt.desktop"],
        ["kde-alt.desktop"], ["two.desktop"]
    ];
    for (let i = 0; i < 100; i++) rows.push(["extra" + i + ".desktop"]);
    const config = { numberRows: 2 };
    const menu = new Function("globalFavorites", "sourceModel", "Plasmoid",
        "let acceptedRows, refilterQueued; const sortModel = { invalidateFilter() {} };\n"
        + methods.join("\n") + "\nreturn { refilter, filter: " + filter + " };")
        (model(pinned), model(rows), { configuration: config });
    menu.refilter();
    for (let i = rows.length - 1; i >= 0; i--)
        expect(menu.filter(i) === (i === 2 || i === 5), "wrong Start row " + i);
    expect(reads === 14, "Start scanned past the visible rows or reread IDs");
    pinned.pop();
    rows.unshift(["two.desktop"]);
    config.numberRows = 1;
    menu.refilter();
    expect(menu.filter(0) && !menu.filter(1) && !menu.filter(5), "stale Start rows");
}

function volume(qml) {
    const methods = qml.match(/^    function \w+\(.*\) \{[\s\S]*?^    \}/gm);
    const names = qml.match(/genericNames: (\[[\s\S]*?\])/)[1];
    const helpers = qml.match(/helperNames: (\(\{[\s\S]*?\}\))/)[1];
    const checks = new Function("expect", "genericNames", "helperNames", `
        let memory = {}, memoryRevision = 0, memoryDirty = false, rows = [];
        let pressedSliders = 0, pendingRebuild = false, writes = 0;
        const saveTimer = { restart() {} };
        const store = { sync() { writes++; } };
        const windowItems = { count: 1, objectAt: () => ({ isWindow: true, appName: "Firefox", pid: 42 }) };
        const inputs = [1, 2].map(index => ({
            stream: { index, volume: 50, muted: false },
            client: { name: "Firefox", properties: { "application.process.id": "42" } }
        }));
        const streamItems = { count: 2, objectAt: i => inputs[i] };
` + methods.join("\n") + `
        rebuild();
        expect(rows.length === 1 && rows[0].streams.length === 2, "stream grouping");
        expect(inputs[0].primaryKey === "firefox" && !inputs[1].primaryKey, "primary stream");
        pressedSliders = 1;
        for (let v = 1; v <= 100; v++) remember("firefox", { volume: v }, false);
        expect(memory.firefox.volume === 100 && writes === 0, "disk write during drag");
        streamItems.count = 0;
        rebuild();
        expect(pendingRebuild && rows[0].streams.length === 2, "row moved during drag");
        pressedSliders = 0;
        flushMemory();
        flushMemory();
        expect(writes === 1 && JSON.parse(store.remembered).firefox.volume === 100, "final volume");
        rebuild();
        expect(rows[0].streams.length === 0, "silent app missing");
        remember("firefox", { muted: true }, true);
        streamItems.count = 2;
        rebuild();
        expect(inputs.every(s => s.stream.volume === 100 && s.stream.muted), "silent settings lost");
        expect(!memory.firefox.pending && !memory.firefox.aliases.includes("pid:42"), "temporary aliases");
        inputs[0].stream = { index: 1, volume: 20, muted: false };
        rebuild();
        expect(rows[0].streams[0] === inputs[0].stream, "reused stream index");
    `);
    checks(expect, JSON.parse(names), JSON.parse(helpers.slice(1, -1)));
}

if (typeof require === "function") {
    const read = path => require("fs").readFileSync(path, "utf8");
    startMenu(read("config/sevenstart/10-recent-programs-once.patch"));
    volume(read("config/volume/Win7NuxFlyout.qml"));
    console.log("Start menu and volume checks passed.");
}
