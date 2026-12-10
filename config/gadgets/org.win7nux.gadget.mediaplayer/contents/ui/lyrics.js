// SPDX-License-Identifier: MIT
.pragma library

const maxLines = 1200;
const maxTextLength = 384 * 1024;

function tidy(text) {
    return (text || "").replace(/\s*[\[(][^\])]*(?:official|lyrics?|video|audio|hd|4k|feat\.?)[^\])]*[\])]/gi, "")
        .replace(/\s+(?:official\s+(?:music\s+)?video|lyrics?\s+video|official\s+audio)\s*$/i, "")
        .replace(/\s*[-|]\s*$/, "").trim();
}

function nameKey(text) {
    return tidy(text).normalize("NFKD").replace(/[\u0300-\u036f]/g, "").toLowerCase()
        .replace(/[’']/g, "").replace(/[\s.,;:!?()[\]{}&/_–—-]+/g, " ").trim();
}

function quality(record) {
    if (!record)
        return 0;
    if (record.hasWordSync)
        return 3;
    return record.syncedLyrics ? 2 : record.plainLyrics ? 1 : 0;
}

function bestMatch(records, title, artist, album, seconds) {
    if (!Array.isArray(records))
        return null;
    const wantedTitle = nameKey(title);
    const wantedArtist = nameKey(artist);
    const wantedAlbum = nameKey(album);
    let best = null;
    let bestScore = -Infinity;
    for (const record of records) {
        const kind = quality(record);
        if (!kind || nameKey(record.trackName || record.name) !== wantedTitle)
            continue;
        const performer = nameKey(record.artistName);
        if (wantedArtist && performer !== wantedArtist
            && !(" " + performer + " ").includes(" " + wantedArtist + " ")
            && !(performer && (" " + wantedArtist + " ").includes(" " + performer + " ")))
            continue;
        const duration = Number(record.duration);
        const difference = seconds > 0 && duration > 0 ? Math.abs(duration - seconds) : 0;
        if (difference > 8)
            continue;
        const score = kind * 20 - difference + (wantedAlbum && nameKey(record.albumName) === wantedAlbum ? 4 : 0);
        if (score > bestScore) {
            best = record;
            bestScore = score;
        }
    }
    return best;
}

function timeScale(actual, recorded) {
    const scale = actual / recorded;
    return actual > 0 && recorded > 0 && Math.abs(scale - 1) <= 0.1 ? scale : 1;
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
        const raw = row.trimStart();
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
        target.text = value.replace(/\s+#.*$/, "").trimEnd();
    }
}

function lyricsfile(source) {
    if (typeof source !== "string" || source.length > maxTextLength)
        return [];
    if (source.trimStart().startsWith("{")) {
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
        const indent = raw.length - raw.trimStart().length;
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
            words[0].text = words[0].text.trimStart();
            words[words.length - 1].text = words[words.length - 1].text.trimEnd();
        }
        result.push({ t: line.start_ms * scale, text: line.text.trim(), words });
    }
    return result.sort((a, b) => a.t - b.t);
}

function decode(record, seconds) {
    if (!record || record.instrumental)
        return { mode: record?.instrumental ? "instrumental" : "missing", lines: [] };
    const scale = timeScale(seconds, Number(record.duration));
    let lines = timedFile(record.lyricsfile, scale);
    if (typeof record.syncedLyrics === "string" && (!lines.some(line => line.text)
        || (!lines.some(line => line.words.length) && /<\d+:\d+(?:\.\d+)?>/.test(record.syncedLyrics)))) {
        const lrc = syncedLrc(record.syncedLyrics.slice(0, maxTextLength), scale);
        if (lrc.some(line => line.text))
            lines = lrc;
    }
    if (lines.some(line => line.text))
        return { mode: lines.some(line => line.words.length) ? "word" : "line", lines };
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

function litWords(words, index, sung, upcoming) {
    const complete = words.slice(0, index + 1).map(word => word.text).join("");
    const remaining = words.slice(index + 1).map(word => word.text).join("");
    return '<font color="' + sung + '">' + escaped(complete) + '</font><font color="' + upcoming + '">' + escaped(remaining) + "</font>";
}
