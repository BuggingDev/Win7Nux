// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC
import org.kde.kcmutils as KCM

// Lyrics: whether they are shown, the panel, and how the lines look and time
KCM.SimpleKCM {
    property alias cfg_compareVideoTiming: compareTiming.checked
    property alias cfg_showLyrics: showLyricsBox.checked
    property alias cfg_lyricsOpen: panelOpenBox.checked
    property alias cfg_lyricPanelSize: panelSizeBox.currentIndex
    property alias cfg_lyricScale: lyricSizeSlider.value
    property alias cfg_lyricAlign: alignBox.currentIndex
    property alias cfg_lyricSpacing: spacingSlider.value
    property alias cfg_lyricDelay: delayBox.value
    property alias cfg_lyricFarFade: farFadeBox.checked
    property alias cfg_lyricColour: lyricColour.color
    property alias cfg_lyricSungColour: sungColour.color

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Lyrics")
        }
        QQC2.CheckBox {
            id: showLyricsBox
            Kirigami.FormData.label: i18n("Source:")
            text: i18n("Show the lyrics of the song")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("The lyrics come from LRCLIB (lrclib.net). To find them, the title, artist, album and length of each track are sent there. Off, nothing is sent.")
        }
        QQC2.CheckBox {
            id: compareTiming
            enabled: showLyricsBox.checked
            text: i18n("Check new YouTube videos for timing differences")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("Uses yt-dlp to compare English captions with LRCLIB. Only timing fingerprints are cached. Previously checked videos work offline.")
        }
        QQC2.CheckBox {
            id: panelOpenBox
            Kirigami.FormData.label: i18n("Panel:")
            text: i18n("Open automatically when a track is shown")
            enabled: showLyricsBox.checked
        }
        QQC2.ComboBox {
            id: panelSizeBox
            Kirigami.FormData.label: i18n("Panel height:")
            model: [i18n("Short"), i18n("Standard"), i18n("Tall")]
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Lines")
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Size:")
            QQC2.Slider {
                id: lyricSizeSlider
                from: 0.7
                to: 1.6
                stepSize: 0.1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(lyricSizeSlider.value * 100) + "%" }
        }
        QQC2.ComboBox {
            id: alignBox
            Kirigami.FormData.label: i18n("Align:")
            model: [i18n("Centre"), i18n("Left"), i18n("Right")]
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Space between lines:")
            QQC2.Slider {
                id: spacingSlider
                from: 0
                to: 6
                stepSize: 0.1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: spacingSlider.value.toFixed(1) }
        }
        QQC2.SpinBox {
            id: delayBox
            Kirigami.FormData.label: i18n("Timing (ms, plus shows them later):")
            from: -3000
            to: 3000
            stepSize: 50
            editable: true
        }
        QQC2.CheckBox {
            id: farFadeBox
            Kirigami.FormData.label: i18n("Fade:")
            text: i18n("The lines away from the one sung")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Colours")
        }
        KQC.ColorButton {
            id: lyricColour
            Kirigami.FormData.label: i18n("Other lines:")
            showAlphaChannel: false
            dialogTitle: i18n("Other lines")
        }
        KQC.ColorButton {
            id: sungColour
            Kirigami.FormData.label: i18n("The line sung:")
            showAlphaChannel: false
            dialogTitle: i18n("The line sung")
        }
    }
}
