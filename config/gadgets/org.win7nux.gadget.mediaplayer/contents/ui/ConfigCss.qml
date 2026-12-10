// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

// Custom CSS: rules for the gadget's parts, applied live. A rule wins over the settings for its part.
KCM.SimpleKCM {
    id: page
    property alias cfg_customCss: cssArea.text

    readonly property string example: "/* a gold title, a bar from red to gold, the groove dark */\n"
        + ".mp-title { color: #ffd54a; font-weight: bold; }\n"
        + ".mp-bar { background: linear-gradient(to right, #ff3b3b, #ffd54a); height: 8px; }\n"
        + ".mp-track { background: #1a1a1a; height: 9px; }\n"
        + ".mp-lyric-now { color: #ffd54a; }\n"

    ColumnLayout {
        width: parent.width
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: i18n("Rules for the parts of the gadget, as in a stylesheet. Sizes are in design pixels, as the drawing has them.")
        }
        QQC2.TextArea {
            id: cssArea
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 16
            font.family: "monospace"
            wrapMode: TextEdit.NoWrap
            placeholderText: i18n("Empty: the settings draw everything.")
        }
        RowLayout {
            QQC2.Button {
                text: i18n("Example")
                onClicked: cssArea.text = page.example
            }
            QQC2.Button {
                text: i18n("Clear")
                onClicked: cssArea.text = ""
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: [
                ".mp-glass: opacity, display",
                ".mp-cover: border-radius, opacity, display",
                ".mp-title, .mp-artist, .mp-time: color, font-family, font-size, font-weight, font-style, text-align, opacity, display",
                ".mp-text: the same, for all of them",
                ".mp-bar: background (a colour or a linear-gradient of up to four), height, border-radius, opacity, display",
                ".mp-track: background, height (the groove, drawn live)",
                ".mp-shine: display",
                ".mp-glow: color (the glows under the pointer)",
                ".mp-glyph: color (Play and Pause)",
                ".mp-lyrics: display (the panel)",
                ".mp-lyric, .mp-lyric-now: color, font-family, font-size, font-weight, font-style, text-align, opacity",
                ".mp-zoom: color, font-size, display (A- and A+)",
                ".mp-chevron: color, display (lyrics button)",
                ":root { --name: value } then var(--name)",
                "Colours: #rgb, #rrggbb, #rrggbbaa, rgb(), rgba(), names. Comments: /* */. Other selectors are ignored."
            ].join("\n")
        }
    }
}
