// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

// Behaviour: what a click on the cover does, the animations, the tooltips, the lightest mode
KCM.SimpleKCM {
    property alias cfg_coverClick: coverClickBox.currentIndex
    property alias cfg_collapsed: coverOnlyBox.checked
    property alias cfg_autoHideIdle: idleHideBox.checked
    property alias cfg_animSpeed: animSlider.value
    property alias cfg_tooltips: tooltipsBox.checked
    property alias cfg_compactControls: compactControlsBox.checked
    property alias cfg_autoCollapse: autoCollapseBox.checked
    property alias cfg_rememberLyrics: rememberLyricsBox.checked
    property alias cfg_trackBanner: trackBannerBox.checked
    property alias cfg_coverAccent: coverAccentBox.checked
    property alias cfg_progressRing: progressRingBox.checked
    property alias cfg_scrollTitles: scrollTitlesBox.checked
    property alias cfg_onlineCovers: onlineBox.checked
    property alias cfg_lightest: lightestBox.checked

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Cover")
        }
        QQC2.ComboBox {
            id: coverClickBox
            Kirigami.FormData.label: i18n("Click on the cover:")
            model: [i18n("Shows only the cover, and back"), i18n("Opens the player"), i18n("Does nothing")]
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
        }
        QQC2.CheckBox {
            id: coverOnlyBox
            Kirigami.FormData.label: i18n("Now:")
            text: i18n("Show only the cover (the layout folded away)")
        }
        QQC2.CheckBox {
            id: compactControlsBox
            text: i18n("Show playback buttons on cover hover")
        }
        QQC2.CheckBox {
            id: autoCollapseBox
            text: i18n("Fold to the cover after 30 seconds paused")
        }
        QQC2.CheckBox {
            id: rememberLyricsBox
            text: i18n("Save up to 64 lyrics locally for offline playback")
        }
        QQC2.CheckBox {
            id: trackBannerBox
            text: i18n("Show track changes on the folded cover")
        }
        QQC2.CheckBox {
            id: coverAccentBox
            text: i18n("Use the cover color for playback progress")
        }
        QQC2.CheckBox {
            id: progressRingBox
            text: i18n("Show a progress ring on the folded cover")
        }
        QQC2.CheckBox {
            id: scrollTitlesBox
            text: i18n("Scroll long titles on hover")
        }
        QQC2.CheckBox {
            id: onlineBox
            text: i18n("Search Cover Art Archive by MusicBrainz ID")
        }
        QQC2.CheckBox {
            id: idleHideBox
            Kirigami.FormData.label: i18n("Desktop:")
            text: i18n("Hide at the nearest edge while paused or idle")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Motion")
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Animation speed:")
            QQC2.Slider {
                id: animSlider
                from: 0
                to: 200
                stepSize: 5
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(animSlider.value) + "%" }
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("0% turns the animations off: the lines, the card and the chevron change at once.")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Help")
        }
        QQC2.CheckBox {
            id: tooltipsBox
            Kirigami.FormData.label: i18n("Tooltips:")
            text: i18n("Show the tooltips of the buttons and the cover")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Lightest")
        }
        QQC2.CheckBox {
            id: lightestBox
            Kirigami.FormData.label: i18n("Mode:")
            text: i18n("No motion, glows, shine or tooltips")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("The look stays. The lightest for a slow machine: nothing moves, nothing glows, and the lyric lines change at once.")
        }
    }
}
