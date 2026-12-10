// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC
import org.kde.kcmutils as KCM

// Bar: the played part of the bar, its shine, and a groove of its own
KCM.SimpleKCM {
    property alias cfg_wmpBar: wmpBarBox.checked
    property alias cfg_barStyle: styleBox.currentIndex
    property alias cfg_barColour: barColour.color
    property alias cfg_barColour2: barColour2.color
    property alias cfg_barHeight: heightSlider.value
    property alias cfg_barRound: roundSlider.value
    property alias cfg_barShine: shineBox.checked
    property alias cfg_barGroove: grooveBox.checked
    property alias cfg_barGrooveColour: grooveColour.color

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Played part")
        }
        QQC2.CheckBox {
            id: wmpBarBox
            Kirigami.FormData.label: i18n("Look:")
            text: i18n("Windows Media Player's blue")
        }
        QQC2.ComboBox {
            id: styleBox
            Kirigami.FormData.label: i18n("Fill:")
            enabled: !wmpBarBox.checked
            model: [i18n("Light to dark, from the colour"), i18n("One colour"), i18n("Two colours")]
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
        }
        KQC.ColorButton {
            id: barColour
            Kirigami.FormData.label: i18n("Colour:")
            enabled: !wmpBarBox.checked
            showAlphaChannel: false
            dialogTitle: i18n("Bar colour")
        }
        KQC.ColorButton {
            id: barColour2
            Kirigami.FormData.label: i18n("Second colour:")
            enabled: !wmpBarBox.checked && styleBox.currentIndex === 2
            showAlphaChannel: false
            dialogTitle: i18n("Second bar colour")
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Thickness:")
            QQC2.Slider {
                id: heightSlider
                from: 2
                to: 14
                stepSize: 0.1
                snapMode: QQC2.Slider.NoSnap
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: heightSlider.value.toFixed(1) + " px" }
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Round ends:")
            QQC2.Slider {
                id: roundSlider
                from: 0
                to: 100
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(roundSlider.value) + "%" }
        }
        QQC2.CheckBox {
            id: shineBox
            Kirigami.FormData.label: i18n("Shine:")
            text: i18n("The shine at the end of the played part")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Groove")
        }
        QQC2.CheckBox {
            id: grooveBox
            Kirigami.FormData.label: i18n("Groove:")
            text: i18n("Draw the groove in its own colour")
        }
        KQC.ColorButton {
            id: grooveColour
            Kirigami.FormData.label: i18n("Groove colour:")
            enabled: grooveBox.checked
            showAlphaChannel: false
            dialogTitle: i18n("Groove colour")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("Off, the groove is the one drawn in the art. A rule of the Custom CSS for .mp-bar or .mp-track overrides these settings.")
        }
    }
}
