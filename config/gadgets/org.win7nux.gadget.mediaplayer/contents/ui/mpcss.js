// SPDX-License-Identifier: MIT
// Win7Nux Media Player: the custom CSS. A small subset, parsed once when its text changes.
//
//   .mp-title { color: gold; font-size: 14px; }   a part: its class
//   .mp-text  { font-family: Georgia, serif; }     a group: the title, the artist, the times, A- A+
//   :root     { --accent: #49caff; }               custom properties, read as var(--accent)
//
// Sizes are design units (the drawing's own px: the gadget scales them with its height).
// Colours: #rgb, #rrggbb, #rrggbbaa, rgb(), rgba(), transparent (or none), or a colour name.
// The bar's background may be a linear-gradient of up to four colours.
// Rules for anything else are ignored, and the part keeps its setting.
.pragma library

function clamp01(x) {
    return Math.max(0, Math.min(1, x));
}

function strip(s) {
    return s.replace(/\/\*[\s\S]*?\*\//g, "");
}

// the "name: value" pairs of a rule's body
function declarations(body) {
    const out = [];
    for (const part of body.split(";")) {
        const i = part.indexOf(":");
        if (i < 0)
            continue;
        const name = part.slice(0, i).trim().toLowerCase();
        const value = part.slice(i + 1).trim();
        if (name && value)
            out.push({ name: name, value: value });
    }
    return out;
}

// the commas outside brackets: rgb(1, 2, 3) is one part
function splitTop(s) {
    const out = [];
    let depth = 0;
    let cur = "";
    for (const ch of s) {
        if (ch === "(")
            depth++;
        else if (ch === ")")
            depth--;
        if (ch === "," && depth === 0) {
            out.push(cur.trim());
            cur = "";
        } else {
            cur += ch;
        }
    }
    if (cur.trim())
        out.push(cur.trim());
    return out;
}

function substitute(value, vars, depth) {
    if (depth > 3 || value.indexOf("var(") < 0)
        return value;
    const next = value.replace(/var\(\s*(--[\w-]+)\s*\)/g,
                               (m, name) => vars[name] !== undefined ? vars[name] : "");
    return substitute(next, vars, depth + 1);
}

// The sheet: { rules: class -> { property: value }, vars: name -> value }
function parse(text) {
    const sheet = { rules: Object.create(null), vars: Object.create(null) };
    if (!text)
        return sheet;
    const src = strip(String(text));
    const block = /([^{}]*)\{([^{}]*)\}/g;
    let m;
    while ((m = block.exec(src)) !== null) {
        for (const d of declarations(m[2]))
            if (d.name.indexOf("--") === 0)
                sheet.vars[d.name] = d.value;
    }
    block.lastIndex = 0;
    while ((m = block.exec(src)) !== null) {
        const decls = declarations(m[2]).filter(d => d.name.indexOf("--") !== 0);
        for (const sel of m[1].split(",")) {
            const s = sel.trim();
            if (!/^\.[\w-]+$/.test(s))          // only .class names a part; :root and the rest are ignored
                continue;
            const name = s.slice(1);
            const rule = sheet.rules[name] || (sheet.rules[name] = Object.create(null));
            for (const d of decls)
                rule[d.name] = d.value;         // a later rule wins
        }
    }
    for (const name in sheet.rules) {
        const rule = sheet.rules[name];
        for (const p in rule)
            rule[p] = substitute(rule[p], sheet.vars, 0);
    }
    return sheet;
}

// The value of the first of the names (a part's class, then its groups) that sets one of the
// properties. props: a property name or a list of them, tried in order for each name.
function raw(sheet, names, props) {
    if (!sheet)
        return undefined;
    const list = Array.isArray(props) ? props : [props];
    for (const n of names) {
        const rule = sheet.rules[n];
        if (!rule)
            continue;
        for (const p of list)
            if (rule[p] !== undefined)
                return rule[p];
    }
    return undefined;
}

function has(sheet, names, prop) {
    return raw(sheet, names, prop) !== undefined;
}

// A colour as QML takes it: a Qt colour, or a name QML knows. null when it is not a colour.
function colourOf(v) {
    if (!v)
        return null;
    const s = String(v).trim().toLowerCase();
    if (s === "transparent" || s === "none")
        return Qt.rgba(0, 0, 0, 0);
    let m = /^#([0-9a-f]+)$/.exec(s);
    if (m) {
        let h = m[1];
        if (h.length === 3 || h.length === 4)
            h = h.split("").map(c => c + c).join("");
        if (h.length !== 6 && h.length !== 8)
            return null;
        const byte = i => parseInt(h.substr(i, 2), 16) / 255;
        return Qt.rgba(byte(0), byte(2), byte(4), h.length === 8 ? byte(6) : 1);
    }
    m = /^rgba?\((.*)\)$/.exec(s);
    if (m) {
        const p = m[1].split(/[\s,\/]+/).filter(x => x !== "");
        if (p.length < 3)
            return null;
        const chan = x => x.slice(-1) === "%" ? parseFloat(x) / 100 : parseFloat(x) / 255;
        const alpha = p.length > 3 ? (p[3].slice(-1) === "%" ? parseFloat(p[3]) / 100 : parseFloat(p[3])) : 1;
        const vals = [chan(p[0]), chan(p[1]), chan(p[2]), alpha];
        if (vals.some(x => isNaN(x)))
            return null;
        return Qt.rgba(clamp01(vals[0]), clamp01(vals[1]), clamp01(vals[2]), clamp01(vals[3]));
    }
    if (/^[a-z]+$/.test(s))
        return s;
    return null;
}

function colour(sheet, names, props, fb) {
    const c = colourOf(raw(sheet, names, props));
    return c === null ? fb : c;
}

// a length in design units (px is optional); fb when not a plain number
function number(sheet, names, prop, fb) {
    const v = raw(sheet, names, prop);
    const m = v === undefined ? null : /^(-?\d*\.?\d+)(px)?$/.exec(String(v).trim());
    return m ? parseFloat(m[1]) : fb;
}

// the first family of font-family, without quotes
function family(sheet, names, fb) {
    const v = raw(sheet, names, "font-family");
    if (v === undefined)
        return fb;
    const first = splitTop(String(v))[0] || "";
    return first.replace(/["']/g, "").trim() || fb;
}

// false when the part is set to display: none
function shown(sheet, names) {
    const v = raw(sheet, names, "display");
    return v === undefined || String(v).trim().toLowerCase() !== "none";
}

function opacity(sheet, names, fb) {
    const v = raw(sheet, names, "opacity");
    const m = v === undefined ? null : /^(\d*\.?\d+)(%?)$/.exec(String(v).trim());
    if (!m)
        return fb;
    return clamp01(parseFloat(m[1]) / (m[2] ? 100 : 1));
}

function bold(sheet, names, fb) {
    const v = raw(sheet, names, "font-weight");
    if (v === undefined)
        return fb;
    const s = String(v).trim().toLowerCase();
    if (s === "bold" || s === "bolder")
        return true;
    if (s === "normal" || s === "lighter")
        return false;
    const n = parseInt(s, 10);
    return isNaN(n) ? fb : n >= 600;
}

function italic(sheet, names, fb) {
    const v = raw(sheet, names, "font-style");
    if (v === undefined)
        return fb;
    const s = String(v).trim().toLowerCase();
    if (s === "italic" || s === "oblique")
        return true;
    if (s === "normal")
        return false;
    return fb;
}

// "left", "center" or "right"
function align(sheet, names, fb) {
    const v = raw(sheet, names, "text-align");
    if (v === undefined)
        return fb;
    const s = String(v).trim().toLowerCase();
    return s === "left" || s === "center" || s === "right" ? s : fb;
}

// exactly four stops, the last one repeated at 1, so the gradient always has four
function pad(stops) {
    const out = stops.slice(0, 4).map(st => ({ c: st.c, p: clamp01(st.p) }));
    while (out.length < 4)
        out.push({ c: out[out.length - 1].c, p: 1 });
    return out;
}

// The direction of a linear-gradient as [vertical, reversed], by its CSS angle or "to" words.
// The default, "to bottom" (180deg), runs top to bottom, as the Qt gradient does.
const DIRECTIONS = {
    "to right": [false, false], "90deg": [false, false],
    "to left": [false, true], "270deg": [false, true],
    "to bottom": [true, false], "180deg": [true, false],
    "to top": [true, true], "0deg": [true, true]
};

// The bar's background: { stops: four of {c, p}, vertical, css }. fb is the setting's own
// { stops, vertical }, used when no rule sets a colour or a gradient.
function fill(sheet, names, fb) {
    const v = raw(sheet, names, ["background-color", "background"]);
    if (v === undefined)
        return { stops: pad(fb.stops), vertical: fb.vertical, css: false };
    const s = String(v).trim();
    const g = /^linear-gradient\((.*)\)$/i.exec(s);
    let parts = g ? splitTop(g[1]) : [s];
    let vertical = true;
    let reversed = false;
    const dir = g && parts.length ? DIRECTIONS[parts[0].toLowerCase().replace(/\s+/g, " ")] : undefined;
    if (dir) {
        vertical = dir[0];
        reversed = dir[1];
        parts = parts.slice(1);
    }
    let stops = [];
    for (const part of parts) {
        const pm = /^(.*\S)\s+(-?\d*\.?\d+)%$/.exec(part);
        const c = colourOf(pm ? pm[1] : part);
        if (c !== null)
            stops.push({ c: c, p: pm ? parseFloat(pm[2]) / 100 : null });
    }
    stops = stops.slice(0, 4);
    if (stops.length === 0)
        return { stops: pad(fb.stops), vertical: fb.vertical, css: false };
    const n = stops.length;
    stops.forEach((st, i) => {
        if (st.p === null)
            st.p = n === 1 ? 0 : i / (n - 1);
    });
    stops.sort((a, b) => a.p - b.p);
    if (reversed)
        stops = stops.map(st => ({ c: st.c, p: 1 - st.p })).reverse();
    return { stops: pad(stops), vertical: vertical, css: true };
}
