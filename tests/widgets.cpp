#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>

#include <cstdio>

static bool load(QJSEngine &engine, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    auto source = QString::fromUtf8(file.readAll());
    source.replace(QStringLiteral(".pragma library"), QString());
    const auto result = engine.evaluate(source, path);
    if (result.isError())
        fprintf(stderr, "%s\n", qPrintable(result.toString()));
    return !result.isError();
}

static bool check(QJSEngine &engine, const char *script)
{
    const auto result = engine.evaluate(QString::fromUtf8(script));
    if (!result.isBool() || !result.toBool()) {
        fprintf(stderr, "Widget check failed: %s\n%s\n", script, qPrintable(result.toString()));
        return false;
    }
    return true;
}

static bool checkDesktop(QJSEngine &engine, const QString &method, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    auto test = engine.globalObject().property(method);
    if (!test.isCallable())
        return false;
    const auto result = test.call({QJSValue(QString::fromUtf8(file.readAll()))});
    if (result.isError())
        fprintf(stderr, "%s: %s\n", qPrintable(path), qPrintable(result.toString()));
    return !result.isError();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2)
        return 2;
    const QString base = QString::fromLocal8Bit(argv[1]);
    QJSEngine lyrics;
    QJSEngine css;
    QJSEngine desktop;
    if (!load(desktop, QStringLiteral("tests/desktop.js")) ||
        !checkDesktop(desktop, QStringLiteral("startMenu"), QStringLiteral("config/sevenstart/10-recent-programs-once.patch")) ||
        !checkDesktop(desktop, QStringLiteral("volume"), QStringLiteral("config/volume/Win7NuxFlyout.qml")))
        return 1;
    if (!load(lyrics, base + QStringLiteral("/lyrics.js")) || !load(css, base + QStringLiteral("/mpcss.js")))
        return 1;
    const bool enhancedLrc = check(lyrics, R"JS(
        const lrc = decode({syncedLyrics: "[offset:+250]\n[00:01.00]<00:01.00>Bir <00:01.40>şarkı\n[00:03.00]Son"}, 0);
        lrc.mode === "word" && lrc.lines[0].t === 750 && lrc.lines[0].words[1].t === 1150
            && indexAt(lrc.lines, 749) === -1 && indexAt(lrc.lines, 2800) === 1;
    )JS");
    const bool timedWords = check(lyrics, R"JS(
        const yaml = 'lines:\n  - text: "Bir şarkı"\n    start_ms: 1000\n    words:\n'
            + '      - text: "Bir "\n        start_ms: 1000\n'
            + '      - text: "şarkı"\n        start_ms: 1600\n';
        const timed = decode({lyricsfile: yaml, duration: 100}, 105);
        timed.mode === "word" && timed.lines[0].text === "Bir şarkı" && timed.lines[0].words[1].t === 1600;
    )JS");
    const bool fallback = check(lyrics, R"JS(
        decode({lyricsfile: "{truncated", plainLyrics: "Bir şarkı"}, 0).mode === "plain"
            && decode({instrumental: true}, 0).mode === "instrumental";
    )JS");
    const bool settings = check(css, R"JS(
        const sheet = parse(':root { --size: 17px; } .mp-title { font-size: var(--size); }');
        number(sheet, ["mp-title"], "font-size", 10) === 17;
    )JS");
    return enhancedLrc && timedWords && fallback && settings ? 0 : 1;
}
