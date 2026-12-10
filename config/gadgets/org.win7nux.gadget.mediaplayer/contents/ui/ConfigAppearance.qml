// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC
import org.kde.kcmutils as KCM

// Appearance: the glass, the colours, the texts and the window (the bar has its own page)
KCM.SimpleKCM {
    property alias cfg_glassOpacity: glassOpacitySlider.value
    property alias cfg_glassTint: glassTintSlider.value
    property alias cfg_glassTintColour: glassTintColour.color
    property alias cfg_textColour: textColour.color
    property alias cfg_subTextColour: subTextColour.color
    property string cfg_fontFamily
    property alias cfg_titleSize: titleSizeSlider.value
    property alias cfg_artistSize: artistSizeSlider.value
    property alias cfg_timeSize: timeSizeSlider.value
    property alias cfg_titleBold: titleBoldBox.checked
    property alias cfg_showTitle: showTitleBox.checked
    property alias cfg_showArtist: showArtistBox.checked
    property alias cfg_showTimes: showTimesBox.checked
    property alias cfg_opacity: windowOpacitySlider.value
    property alias cfg_panelHeight: heightBox.value
    property alias cfg_locked: lockedBox.checked

    function fontIndex() {
        return Math.max(0, fontBox.model.indexOf(cfg_fontFamily));
    }
    // a reset from the dialog's defaults moves the box as well
    onCfg_fontFamilyChanged: fontBox.currentIndex = fontIndex()

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Glass")
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Opacity:")
            QQC2.Slider {
                id: glassOpacitySlider
                from: 0
                to: 100
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(glassOpacitySlider.value) + "%" }
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Tint:")
            QQC2.Slider {
                id: glassTintSlider
                from: 0
                to: 100
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(glassTintSlider.value) + "%" }
        }
        KQC.ColorButton {
            id: glassTintColour
            Kirigami.FormData.label: i18n("Tint colour:")
            enabled: glassTintSlider.value > 0
            showAlphaChannel: false
            dialogTitle: i18n("Tint colour")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Colours")
        }
        KQC.ColorButton {
            id: textColour
            Kirigami.FormData.label: i18n("Title and times:")
            showAlphaChannel: false
            dialogTitle: i18n("Title and times")
        }
        KQC.ColorButton {
            id: subTextColour
            Kirigami.FormData.label: i18n("Artist and album:")
            showAlphaChannel: false
            dialogTitle: i18n("Artist and album")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Text")
        }
        QQC2.ComboBox {
            id: fontBox
            Kirigami.FormData.label: i18n("Font:")
            model: Qt.fontFamilies()
            currentIndex: fontIndex()
            onActivated: cfg_fontFamily = currentText
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Title size:")
            QQC2.Slider {
                id: titleSizeSlider
                from: 8
                to: 20
                stepSize: 0.1
                snapMode: QQC2.Slider.NoSnap
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: titleSizeSlider.value.toFixed(1) + " px" }
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Artist size:")
            QQC2.Slider {
                id: artistSizeSlider
                from: 7
                to: 16
                stepSize: 0.1
                snapMode: QQC2.Slider.NoSnap
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: artistSizeSlider.value.toFixed(1) + " px" }
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Times size:")
            QQC2.Slider {
                id: timeSizeSlider
                from: 6
                to: 12
                stepSize: 0.05
                snapMode: QQC2.Slider.NoSnap
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: timeSizeSlider.value.toFixed(2) + " px" }
        }
        QQC2.CheckBox {
            id: titleBoldBox
            Kirigami.FormData.label: i18n("Title:")
            text: i18n("Bold")
        }
        QQC2.CheckBox {
            id: showTitleBox
            Kirigami.FormData.label: i18n("Show:")
            text: i18n("The title")
        }
        QQC2.CheckBox {
            id: showArtistBox
            text: i18n("The artist and album")
        }
        QQC2.CheckBox {
            id: showTimesBox
            text: i18n("The times")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Window")
        }
        RowLayout {
            Kirigami.FormData.label: i18n("Opacity when the pointer is away:")
            QQC2.Slider {
                id: windowOpacitySlider
                from: 20
                to: 100
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            }
            QQC2.Label { text: Math.round(windowOpacitySlider.value) + "%" }
        }
        QQC2.SpinBox {
            id: heightBox
            Kirigami.FormData.label: i18n("Height (gadget pixels):")
            from: 240
            to: 1300
            stepSize: 4
            editable: true
        }
        QQC2.CheckBox {
            id: lockedBox
            Kirigami.FormData.label: i18n("Size:")
            text: i18n("Lock the size")
        }
    }
}
