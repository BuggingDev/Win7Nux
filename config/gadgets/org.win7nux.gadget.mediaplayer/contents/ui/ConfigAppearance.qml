// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC
import org.kde.kcmutils as KCM

// Appearance: the glass, the colours, the texts and the window (the bar has its own page)
KCM.SimpleKCM {
    id: page
    property alias cfg_glassOpacity: glassOpacitySlider.value
    property alias cfg_glassTint: glassTintSlider.value
    property alias cfg_glassTintColour: glassTintColour.color
    property alias cfg_coverLayout: coverLayoutBox.currentIndex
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
    property alias cfg_metadataAlign: metadataAlignBox.currentIndex
    property alias cfg_opacity: windowOpacitySlider.value
    property alias cfg_panelHeight: heightBox.value
    property alias cfg_locked: lockedBox.checked
    property bool cfg_wmpBar
    property int cfg_barStyle
    property color cfg_barColour
    property color cfg_barColour2
    property color cfg_lyricColour
    property color cfg_lyricSungColour

    readonly property var palettes: [
        {
            name: i18n("Aero Blue"),
            colours: {
                glassOpacity: 50, glassTint: 0, glassTintColour: "#3f7fd6",
                textColour: "#ffffff", subTextColour: "#d5e0ee",
                wmpBar: true, barStyle: 0, barColour: "#49caff", barColour2: "#1f5fa8",
                lyricColour: "#b0c3dc", lyricSungColour: "#ffffff"
            }
        },
        {
            name: i18n("Graphite"),
            colours: {
                glassOpacity: 90, glassTint: 72, glassTintColour: "#222c38",
                textColour: "#f5f7fa", subTextColour: "#c7d0dc",
                wmpBar: false, barStyle: 1, barColour: "#accbfa", barColour2: "#577ba8",
                lyricColour: "#bdc9d9", lyricSungColour: "#eaf4ff"
            }
        },
        {
            name: i18n("Jade"),
            colours: {
                glassOpacity: 76, glassTint: 68, glassTintColour: "#164437",
                textColour: "#f2fff9", subTextColour: "#c4eadb",
                wmpBar: false, barStyle: 2, barColour: "#26a78c", barColour2: "#9af3c7",
                lyricColour: "#add4ca", lyricSungColour: "#cbffdf"
            }
        },
        {
            name: i18n("Amber"),
            colours: {
                glassOpacity: 82, glassTint: 65, glassTintColour: "#4d2b23",
                textColour: "#fff8ed", subTextColour: "#efcfb3",
                wmpBar: false, barStyle: 2, barColour: "#d97b45", barColour2: "#ffd48b",
                lyricColour: "#dbc1a7", lyricSungColour: "#ffddab"
            }
        }
    ]

    function applyPalette(colours) {
        for (const key of Object.keys(colours))
            page["cfg_" + key] = colours[key];
    }

    function previewGlass(colour) {
        const tint = cfg_glassTintColour;
        return Qt.tint(colour, Qt.rgba(tint.r, tint.g, tint.b, cfg_glassTint / 100));
    }

    function fontIndex() {
        return Math.max(0, fontBox.model.indexOf(cfg_fontFamily));
    }
    // a reset from the dialog's defaults moves the box as well
    onCfg_fontFamilyChanged: fontBox.currentIndex = fontIndex()

    Kirigami.FormLayout {
        QQC2.ComboBox {
            Kirigami.FormData.label: i18n("Color preset:")
            Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            model: page.palettes
            textRole: "name"
            currentIndex: -1
            displayText: currentIndex < 0 ? i18n("Choose a palette") : currentText
            onActivated: index => page.applyPalette(page.palettes[index].colours)
        }

        Item {
            id: preview
            Kirigami.FormData.label: i18n("Preview:")
            readonly property int margin: Kirigami.Units.largeSpacing
            readonly property int alignment: [Text.AlignHCenter, Text.AlignLeft, Text.AlignRight][page.cfg_metadataAlign] ?? Text.AlignHCenter
            implicitWidth: Kirigami.Units.gridUnit * 14
            implicitHeight: previewContents.implicitHeight + 2 * margin

            Rectangle {
                anchors.fill: parent
                radius: preview.margin
                color: "#203650"
            }

            Rectangle {
                anchors.fill: parent
                radius: preview.margin
                opacity: page.cfg_glassOpacity / 100
                border.color: "#b8acd3ec"
                gradient: Gradient {
                    GradientStop { position: 0; color: page.previewGlass("#9cd7f0") }
                    GradientStop { position: 0.26; color: page.previewGlass("#36618b") }
                    GradientStop { position: 1; color: page.previewGlass("#0f1d2e") }
                }
            }

            ColumnLayout {
                id: previewContents
                anchors.fill: parent
                anchors.margins: preview.margin
                spacing: Kirigami.Units.smallSpacing

                Kirigami.Icon {
                    readonly property int artworkSize: page.cfg_coverLayout === 1
                        ? Kirigami.Units.iconSizes.small : Kirigami.Units.iconSizes.medium
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: artworkSize
                    Layout.preferredHeight: artworkSize
                    visible: page.cfg_coverLayout !== 2
                    source: "audio-x-generic"
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: page.cfg_showTitle
                    horizontalAlignment: preview.alignment
                    text: i18n("Track title")
                    color: page.cfg_textColour
                    font.family: page.cfg_fontFamily
                    font.bold: page.cfg_titleBold
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: page.cfg_showArtist
                    horizontalAlignment: preview.alignment
                    text: i18n("Artist")
                    color: page.cfg_subTextColour
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 5
                    radius: 2.5
                    color: "#660d1d30"
                    Rectangle {
                        width: parent.width * 0.62
                        height: parent.height
                        radius: parent.radius
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: page.cfg_wmpBar ? "#49caff" : page.cfg_barColour }
                            GradientStop { position: 1; color: page.cfg_wmpBar ? "#49caff"
                                : page.cfg_barStyle === 2 ? page.cfg_barColour2 : page.cfg_barColour }
                        }
                    }
                }
                QQC2.Label {
                    text: i18n("Current lyric")
                    color: page.cfg_lyricSungColour
                    font.bold: true
                }
                QQC2.Label {
                    text: i18n("Next lyric")
                    color: page.cfg_lyricColour
                }
            }
        }

        QQC2.ComboBox {
            id: coverLayoutBox
            Kirigami.FormData.label: i18n("Album cover:")
            model: [i18n("Full"), i18n("Small"), i18n("Controls only")]
        }
        QQC2.ComboBox {
            id: metadataAlignBox
            Kirigami.FormData.label: i18n("Track text alignment:")
            model: [i18n("Centre"), i18n("Left"), i18n("Right")]
        }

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
