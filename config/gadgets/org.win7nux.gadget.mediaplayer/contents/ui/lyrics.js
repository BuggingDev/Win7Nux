// SPDX-License-Identifier: MIT
.pragma library

const maxLines = 1200;
const maxTextLength = 384 * 1024;

function tidy(text) {
    return (text || "").replace(/\s*[\[(][^\])]*(?:official|lyrics?|video|audio|hd|4k|feat\.?)[^\])]*[\])]/gi, "")
        .replace(/\s+(?:official\s+(?:music\s+)?video|lyrics?\s+video|official\s+audio)\s*$/i, "")
        .replace(/\s*[-|]\s*$/, "").trim();
}

function artistName(text) {
    return tidy(text).replace(/\s+[-–—]\s*Topic$/i, "").trim();
}

// Keep version labels (Live, Remix) while ignoring channel and guest credits.
function songTitle(text) {
    const cleaned = tidy(text);
    return cleaned.replace(/\s+(?:featuring|feat\.?|ft\.?)\s+[^()[\]]+/i, " ").trim() || cleaned;
}

function songInfo(title, performer, album) {
    const artist = artistName(performer);
    const match = title.match(/^(.+?)\s+[-–—]\s+(.+)$/);
    if (match && !album) {
        const prefix = nameKey(match[1]);
        const artistKey = nameKey(artist);
        const version = /^(?:live|remix|remaster(?:ed)?|acoustic|sped up|slowed|radio edit)\b/i.test(match[2]);
        if (prefix === artistKey || (!version && !/\s[-–—]\s*Topic$/i.test(performer)))
            return { title: songTitle(match[2]) || title, artist: artistName(match[1]) };
    }
    return { title: songTitle(title) || title, artist };
}

function nameKey(text) {
    return tidy(text).normalize("NFKD").replace(/[\u0300-\u036f]/g, "").toLowerCase()
        .replace(/[’']/g, "").replace(/[\s.,;:!?()[\]{}&/_–—-]+/g, " ").trim();
}

function quality(record) {
    if (!record)
        return 0;
    if (record.hasWordSync && record.lyricsfile)
        return 3;
    if (typeof record.syncedLyrics === "string" && /\[\d+:\d+/.test(record.syncedLyrics))
        return record.hasWordSync ? 3 : 2;
    return record.plainLyrics ? 1 : 0;
}

function bestMatch(records, title, artist, album, seconds, video = false) {
    if (!Array.isArray(records))
        return null;
    const wantedTitle = nameKey(songTitle(title));
    const wantedArtist = nameKey(artistName(artist));
    const wantedAlbum = nameKey(album);
    let best = null;
    let bestScore = -Infinity;
    for (const record of records) {
        const kind = quality(record);
        if (!kind || nameKey(songTitle(record.trackName || record.name)) !== wantedTitle)
            continue;
        const performer = nameKey(artistName(record.artistName));
        if (wantedArtist && performer !== wantedArtist
            && !(" " + performer + " ").includes(" " + wantedArtist + " ")
            && !(performer && (" " + wantedArtist + " ").includes(" " + performer + " ")))
            continue;
        const duration = Number(record.duration);
        const difference = seconds > 0 && duration > 0 ? Math.abs(duration - seconds) : 0;
        if (difference > (video ? 16 : 8))
            continue;
        const score = (difference > 8 ? -100 : 0) + (kind >= 2 ? 30 : 0) + (kind === 3 ? 1 : 0)
            + (performer === wantedArtist ? 1 : 0)
            + (wantedAlbum && nameKey(record.albumName) === wantedAlbum ? 3 : 0)
            - (seconds > 0 && !(duration > 0) ? 12 : difference * 2);
        if (score > bestScore) {
            best = record;
            bestScore = score;
        }
    }
    if (best && seconds > 0 && best.duration > 0 && Math.abs(best.duration - seconds) > 8)
        return Object.assign({}, best, { needsTiming: true });
    return best;
}

function median(values) {
    const sorted = values.slice().sort((a, b) => a - b);
    const mid = Math.floor(sorted.length / 2);
    return (sorted[mid] + sorted[(sorted.length - 1) >> 1]) / 2;
}

// Compare unique phrases spread across the track. Ignore repeated choruses.
function alignment(lines, marks) {
    if (!marks || Object.keys(marks).length < 8)
        return null;
    const keys = lines.map(line => line.text.toLowerCase().replace(/[^a-z0-9]/g, ""));
    function matches(joinNext) {
        const unique = new Map();
        for (let i = 0; i < lines.length; ++i) {
            let key = keys[i];
            if (joinNext) {
                if (!key || !keys[i + 1] || lines[i + 1].t - lines[i].t > 5000)
                    continue;
                key += keys[i + 1];
            }
            if (key.length < 9)
                continue;
            const stamp = marks[Qt.md5(key)];
            if (Number.isSafeInteger(stamp))
                unique.set(key, unique.has(key) ? null : { t: lines[i].t, d: stamp - lines[i].t });
        }
        return Array.from(unique.values()).filter(Boolean);
    }
    const pairs = matches(false);
    if (pairs.length < 8) {
        // A caption can also contain two short lyric lines.
        const used = new Set(pairs.map(p => p.t));
        const stamps = new Set(pairs.map(p => p.t + p.d));
        for (const p of matches(true)) {
            if (!used.has(p.t) && !stamps.has(p.t + p.d)) {
                pairs.push(p);
                used.add(p.t);
                stamps.add(p.t + p.d);
            }
        }
        pairs.sort((a, b) => a.t - b.t);
    }
    if (pairs.length < 8)
        return null;
    const shift = median(pairs.map(p => p.d));
    const coversTrack = anchors => anchors.length >= Math.max(6, pairs.length * 0.7)
        && anchors[anchors.length - 1].t - anchors[0].t >= Math.max(30000, lines[lines.length - 1].t * 0.4);
    const errors = points => pairs.map(p => Math.abs(p.d - correctionAt(points, p.t))).sort((a, b) => a - b);
    const before = median(pairs.map(p => Math.abs(p.d)));
    // Estimate clock drift from widely separated phrases. A long intro
    // alone changes the offset, not the playback speed.
    const first = pairs[0].t, last = pairs[pairs.length - 1].t;
    if (last - first >= 60000) {
        const slopes = [];
        const n = Math.floor(pairs.length / 2);
        for (let i = 0; i < n; ++i) {
            const a = pairs[i], b = pairs[pairs.length - n + i];
            if (b.t - a.t >= 30000)
                slopes.push((b.d - a.d) / (b.t - a.t));
        }
        if (slopes.length >= 4) {
            const slope = median(slopes);
            const base = median(pairs.map(p => p.d - slope * p.t));
            const drift = [first, last].map(t => ({ t, d: base + slope * t }));
            const residual = p => Math.abs(p.d - correctionAt(drift, p.t));
            const after = median(pairs.map(residual));
            if (Math.abs(slope) <= 0.04 && drift.every(p => Math.abs(p.d) <= 8000)
                    && after + 120 < Math.min(before, median(errors([{ t: 0, d: shift }])))
                    && coversTrack(pairs.filter(p => residual(p) <= 250)))
                return { points: drift, before, after, count: pairs.length };
        }
    }
    const good = pairs.filter(p => Math.abs(p.d - shift) <= 950);
    if (!coversTrack(good) || Math.abs(shift) > 90000)
        return null;
    const offset = median(good.map(p => p.d));
    let points = [{t: 0, d: offset}];
    // Long video intros need tight agreement across distant verses.
    if (Math.abs(shift) > 8000) {
        const tight = pairs.filter(p => Math.abs(p.d - offset) <= 550);
        if (!coversTrack(tight) || tight.length < 8)
            return null;
        return { points, before, after: median(errors(points)), count: pairs.length };
    }
    // A video cut can change the delay between verses. Require several
    // agreeing anchors per section and interpolate only across the gap.
    const sections = [];
    let section = [];
    for (const pair of pairs) {
        if (section.length && pair.t - section[section.length - 1].t >= 12000) {
            sections.push(section);
            section = [];
        }
        section.push(pair);
    }
    sections.push(section);
    const candidates = [];
    for (const group of sections) {
        if (group.length < 3)
            continue;
        const d = median(group.map(p => p.d));
        const close = group.filter(p => Math.abs(p.d - d) <= 500);
        if (close.length < Math.max(3, group.length * 0.65) || Math.abs(d) > 8000)
            continue;
        const prev = candidates[candidates.length - 1];
        if (prev && Math.abs(prev.d - d) > (group[0].t - prev.t) / 2)
            continue;
        candidates.push({ t: group[0].t, d }, { t: group[group.length - 1].t, d });
    }
    if (candidates.length >= 4) {
        const flat = errors(points), split = errors(candidates);
        const tail = Math.floor(pairs.length * 0.8);
        if (split[tail] + 200 < flat[tail] && median(split) <= median(flat))
            points = candidates;
    }
    const after = median(errors(points));
    return after <= 450 && after + 120 < before ? { points, before, after, count: pairs.length } : null;
}

function correctionAt(points, t) {
    const i = indexAt(points, t);
    if (i < 0)
        return points[0].d;
    const a = points[i], b = points[i + 1];
    return b ? a.d + (b.d - a.d) * (t - a.t) / (b.t - a.t) : a.d;
}

function alignedLines(lines, adjustment) {
    if (!adjustment)
        return lines;
    const corrected = t => Math.max(0, Math.round(t + correctionAt(adjustment.points, t)));
    return lines.map(line => ({ text: line.text, t: corrected(line.t),
        words: line.words.map(word => ({ text: word.text, t: corrected(word.t) })) }));
}

function syncedLrc(source, scale) {
    const lines = [];
    const offsetMatch = source.match(/^\s*\[offset:\s*([+-]?\d+)\s*\]/im);
    // A positive [offset] brings the displayed lyrics forward.
    const offset = offsetMatch ? -Number(offsetMatch[1]) : 0;
    const stamp = /\[(\d+):(\d+(?:\.\d+)?)\]/gy;
    const cue = /<(\d+):(\d+(?:\.\d+)?)>/g;
    const ms = match => (Number(match[1]) * 60 + Number(match[2])) * 1000;
    for (const row of source.split(/\r?\n/)) {
        if (lines.length >= maxLines)
            break;
        const raw = row.replace(/^\s+/, "");
        const times = [];
        stamp.lastIndex = 0;
        let match, end = 0;
        while ((match = stamp.exec(raw)) !== null && times.length < 32) {
            times.push(ms(match));
            end = stamp.lastIndex;
        }
        if (!times.length)
            continue;
        const body = raw.slice(end).trim();
        const markers = [];
        cue.lastIndex = 0;
        while ((match = cue.exec(body)) !== null && markers.length <= 180)
            markers.push(match);
        const text = body.replace(cue, "").trim();
        for (const t of times) {
            const words = [];
            let previous = t;
            if (markers.length && markers[0].index === 0 && markers.length <= 180) {
                for (let i = 0; i < markers.length; ++i) {
                    const marker = markers[i];
                    const at = t + ms(marker) - times[0];
                    if (at < previous) {
                        words.length = 0;
                        break;
                    }
                    const segment = body.slice(marker.index + marker[0].length, markers[i + 1]?.index ?? body.length);
                    if (segment)
                        words.push({ t: Math.max(0, (at + offset) * scale), text: segment });
                    previous = at;
                }
            }
            lines.push({ t: Math.max(0, (t + offset) * scale), text, words });
        }
    }
    return lines.sort((a, b) => a.t - b.t);
}

// Read the block mappings used by Lyricsfile's line and word lists. Other
// YAML representations can still be displayed from the record's LRC or text.
function readField(target, field) {
    const match = field.match(/^(text|start_ms|end_ms)\s*:\s*(.*)$/);
    if (!match)
        return;
    const [, key, value] = match;
    if (key !== "text") {
        if (/^\d+(?:\s+#.*)?$/.test(value))
            target[key] = Number.parseInt(value, 10);
        return;
    }
    const doubleQuoted = value.match(/^("(?:[^"\\]|\\.)*")\s*(?:#.*)?$/);
    const singleQuoted = value.match(/^'((?:[^']|'')*)'\s*(?:#.*)?$/);
    if (doubleQuoted) {
        try { target.text = JSON.parse(doubleQuoted[1]); } catch (e) {}
    } else if (singleQuoted) {
        target.text = singleQuoted[1].replace(/''/g, "'");
    } else if (!/^["'|>&*!{[]/.test(value)) {
        target.text = value.replace(/\s+(?:#.*)?$/, "");
    }
}

function lyricsfile(source) {
    if (typeof source !== "string" || source.length > maxTextLength)
        return [];
    if (/^\s*\{/.test(source)) {
        try { return JSON.parse(source)?.lines || []; } catch (e) { return []; }
    }
    const result = [];
    let inLines = false;
    let lineIndent = -1;
    let lineFields = -1;
    let wordIndent = -1;
    let wordFields = -1;
    let line = null;
    let word = null;
    let inWords = false;
    for (const raw of source.replace(/^\uFEFF/, "").split(/\r?\n/)) {
        if (!inLines) {
            inLines = /^lines:\s*(?:#.*)?$/.test(raw);
            continue;
        }
        const value = raw.trim();
        if (!value || value.startsWith("#"))
            continue;
        const indent = raw.search(/\S/);
        const entry = value.match(/^-(\s+|$)(.*)$/);
        if (entry && (lineIndent < 0 || indent === lineIndent)) {
            if (result.length >= maxLines)
                break;
            lineIndent = indent;
            lineFields = indent + 1 + Math.max(1, entry[1].length);
            line = { words: [] };
            result.push(line);
            readField(line, entry[2]);
            inWords = false;
            word = null;
        } else if (entry && line && inWords && indent >= lineFields) {
            wordIndent = indent;
            wordFields = indent + 1 + Math.max(1, entry[1].length);
            word = {};
            if (line.words.length < 180)
                line.words.push(word);
            readField(word, entry[2]);
        } else if (!line || indent <= lineIndent) {
            break;
        } else if (indent === lineFields) {
            inWords = /^words:\s*(?:#.*)?$/.test(value);
            word = null;
            readField(line, value);
        } else if (inWords && word && indent > wordIndent && indent === wordFields) {
            readField(word, value);
        }
    }
    return result;
}

function timedFile(source, scale) {
    const records = lyricsfile(source);
    if (!Array.isArray(records) || records.length > maxLines)
        return [];
    const result = [];
    for (const line of records) {
        if (!line || typeof line.text !== "string" || !Number.isSafeInteger(line.start_ms) || line.start_ms < 0)
            return [];
        const words = [];
        if (Array.isArray(line.words) && line.words.length <= 180) {
            let previous = line.start_ms;
            for (const word of line.words) {
                if (!word || typeof word.text !== "string" || !Number.isSafeInteger(word.start_ms) || word.start_ms < previous) {
                    words.length = 0;
                    break;
                }
                words.push({ t: word.start_ms * scale, text: word.text });
                previous = word.start_ms;
            }
        }
        // A partly decoded word list must not replace any part of the line.
        if (words.map(word => word.text).join("").trim() !== line.text.trim())
            words.length = 0;
        if (words.length) {
            words[0].text = words[0].text.replace(/^\s+/, "");
            words[words.length - 1].text = words[words.length - 1].text.replace(/\s+$/, "");
        }
        result.push({ t: line.start_ms * scale, text: line.text.trim(), words });
    }
    return result.sort((a, b) => a.t - b.t);
}

function decode(record, seconds) {
    if (!record || record.instrumental)
        return { mode: record?.instrumental ? "instrumental" : "missing", lines: [] };
    // Different intro or outro lengths do not imply a change of tempo.
    const scale = 1;
    let lines = timedFile(record.lyricsfile, scale);
    if (typeof record.syncedLyrics === "string" && (!lines.some(line => line.text)
        || (!lines.some(line => line.words.length) && /<\d+:\d+(?:\.\d+)?>/.test(record.syncedLyrics)))) {
        const lrc = syncedLrc(record.syncedLyrics.slice(0, maxTextLength), scale);
        if (lrc.some(line => line.text))
            lines = lrc;
    }
    if (lines.some(line => line.text))
        return { mode: record.needsTiming ? "candidate" : lines.some(line => line.words.length) ? "word" : "line", lines };
    if (typeof record.plainLyrics === "string") {
        lines = record.plainLyrics.slice(0, maxTextLength).split(/\r?\n/).map(line => line.trim()).filter(Boolean)
            .slice(0, maxLines).map(text => ({ t: -1, text, words: [] }));
    } else {
        lines = [];
    }
    return { mode: lines.length ? "plain" : "missing", lines };
}

function indexAt(entries, moment) {
    let lo = 0, hi = entries.length;
    while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (entries[mid].t <= moment)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo - 1;
}

function escaped(text) {
    return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\r?\n/g, "<br>");
}

function litWords(words, index, sung, upcoming, active) {
    return words.map((word, i) => {
        const color = i === index ? active : i < index ? sung : upcoming;
        return '<font color="' + color + '">' + escaped(word.text) + '</font>';
    }).join("");
}
