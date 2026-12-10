/*
    Win7Nux Calendar gadget: a day page and a month view (click to switch);
    the larger size shows both. Drawn in QML, names from the locale.
    Measured against Windows 7's calendar at 100 %: a 123 x 127 px page under
    a row of spiral rings; the day page is orange with white text, the month
    page is white with the day in an orange square.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.clock
import "gadget" as Gadget

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Clock { id: clock } // minute updates: enough for a date

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        zoomable: true
        sizeToggle: true
        bodyWidth: (large ? 256 : 130) * u
        bodyHeight: 140 * u

        readonly property int dayKey: {
            const now = clock.dateTime;
            return now.getFullYear() * 10000 + (now.getMonth() + 1) * 100 + now.getDate();
        }
        readonly property date today: new Date(Math.floor(dayKey / 10000),
                                               Math.floor(dayKey / 100) % 100 - 1, dayKey % 100)
        property var selectedDate: null
        readonly property date shown: selectedDate || today
        readonly property bool showMonth: large || Plasmoid.configuration.monthView
        readonly property bool showDay: large || !Plasmoid.configuration.monthView
        readonly property var loc: Qt.locale()
        readonly property color orange: "#ec6a12"

        // A page with spiral rings along its top
        component Page: Item {
            id: pg
            property color topColor
            property color bottomColor
            property color edgeColor
            default property alias content: paper.data
            width: 126 * frame.u
            height: 140 * frame.u
            Rectangle { // drop shadow
                x: 2 * frame.u; y: 11 * frame.u
                width: 124 * frame.u; height: 128 * frame.u; radius: 3 * frame.u
                color: "#40000000"
            }
            Rectangle {
                id: paper
                x: frame.u; y: 9 * frame.u
                width: 123 * frame.u; height: 127 * frame.u
                radius: 2 * frame.u
                border.color: pg.edgeColor
                gradient: Gradient {
                    GradientStop { position: 0; color: pg.topColor }
                    GradientStop { position: 1; color: pg.bottomColor }
                }
            }
            Row { // 12 rings
                x: 7 * frame.u; y: 2 * frame.u
                spacing: 4.3 * frame.u
                Repeater {
                    model: 12
                    Item {
                        width: 5.5 * frame.u; height: 12 * frame.u
                        Rectangle { // hole in the page
                            x: 0.5 * frame.u; y: 8 * frame.u
                            width: 4.5 * frame.u; height: 3 * frame.u; radius: height / 2
                            color: "#50000000"
                        }
                        Rectangle { // wire loop
                            x: 1 * frame.u; y: 0
                            width: 3.5 * frame.u; height: 10 * frame.u; radius: 1.5 * frame.u
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: "#6c6c6c" }
                                GradientStop { position: 0.45; color: "#ffffff" }
                                GradientStop { position: 1; color: "#8a8a8a" }
                            }
                            border.color: "#404040"
                            border.width: Math.max(1, 0.6 * frame.u)
                        }
                    }
                }
            }
        }

        component DayPage: Page {
            topColor: "#fa7a22"; bottomColor: "#d65400"; edgeColor: "#b04800"
            Text {
                y: 13 * frame.u
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: frame.loc.toString(frame.shown, "dddd")
                color: "white"; font.pixelSize: 13 * frame.u
            }
            Text {
                y: 24 * frame.u
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: frame.shown.getDate()
                color: "white"; font.pixelSize: 66 * frame.u; font.weight: Font.Light
            }
            Text {
                anchors.bottom: parent.bottom; anchors.bottomMargin: 8 * frame.u
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: frame.loc.toString(frame.shown, "MMMM yyyy")
                color: "white"; font.pixelSize: 13 * frame.u
            }
            MouseArea {
                anchors.fill: parent
                enabled: !frame.large
                onClicked: Plasmoid.configuration.monthView = true
            }
        }

        component MonthPage: Page {
            id: month
            topColor: "#ffffff"; bottomColor: "#dcdcdc"; edgeColor: "#a8a8a8"
            readonly property int year: frame.shown.getFullYear()
            readonly property int mon: frame.shown.getMonth()
            readonly property int first: (new Date(year, mon, 1).getDay() - frame.loc.firstDayOfWeek + 7) % 7
            readonly property int days: new Date(year, mon + 1, 0).getDate()
            readonly property int prevDays: new Date(year, mon, 0).getDate()
            readonly property real col: 16.3 * frame.u

            function step(n) { frame.selectedDate = new Date(year, mon + n, 1); }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 4 * frame.u
                text: frame.loc.toString(frame.shown, "MMM yy")
                color: "#202020"; font.pixelSize: 12 * frame.u
                Accessible.role: Accessible.Button
                Accessible.name: i18n("Return to today")
                Accessible.onPressAction: frame.selectedDate = null
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: frame.selectedDate = null
                }
            }
            Repeater {
                model: [-1, 1]
                Text {
                    required property int modelData
                    x: modelData < 0 ? 7 * frame.u : parent.width - width - 7 * frame.u
                    y: 3 * frame.u
                    text: modelData < 0 ? "◀" : "▶"
                    color: arrow.containsMouse ? "#505050" : "#9a9a9a"
                    font.pixelSize: 10 * frame.u
                    MouseArea { id: arrow; anchors.fill: parent; anchors.margins: -4 * frame.u; hoverEnabled: true; onClicked: month.step(parent.modelData) }
                }
            }
            // faint column rules
            Repeater {
                model: 6
                Rectangle {
                    required property int index
                    x: 4 * frame.u + (index + 1) * month.col
                    y: 20 * frame.u; width: Math.max(1, frame.u); height: 101 * frame.u
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#00000000" }
                        GradientStop { position: 0.3; color: "#14000000" }
                        GradientStop { position: 1; color: "#00000000" }
                    }
                }
            }
            Grid {
                x: 4 * frame.u; y: 21 * frame.u
                columns: 7
                Repeater {
                    model: 7
                    Text {
                        required property int index
                        readonly property int wd: (index + frame.loc.firstDayOfWeek) % 7
                        width: month.col; height: 14 * frame.u
                        horizontalAlignment: Text.AlignHCenter
                        text: frame.loc.dayName(wd, Locale.NarrowFormat)
                        color: wd === frame.today.getDay() && month.mon === frame.today.getMonth()
                               && month.year === frame.today.getFullYear() ? frame.orange : "#707070"
                        font.pixelSize: 10.5 * frame.u; font.bold: true
                    }
                }
                Repeater {
                    model: 42
                    Item {
                        required property int index
                        readonly property int day: index - month.first + 1
                        readonly property bool inMonth: day >= 1 && day <= month.days
                        readonly property int label: day < 1 ? month.prevDays + day : day > month.days ? day - month.days : day
                        readonly property bool isToday: inMonth && day === frame.today.getDate()
                            && month.mon === frame.today.getMonth() && month.year === frame.today.getFullYear()
                        width: month.col; height: 14.6 * frame.u
                        Rectangle {
                            anchors.centerIn: parent
                            width: month.col - 1.5 * frame.u; height: parent.height
                            visible: parent.isToday || cell.containsMouse && parent.inMonth
                            color: parent.isToday ? frame.orange : "#e0e8f0"
                        }
                        Text {
                            anchors.centerIn: parent
                            text: parent.label
                            color: parent.isToday ? "white" : parent.inMonth ? "#1a1a1a" : "#c0c0c0"
                            font.pixelSize: 10.5 * frame.u
                        }
                        MouseArea {
                            id: cell
                            anchors.fill: parent; hoverEnabled: true
                            enabled: parent.inMonth
                            onClicked: {
                                frame.selectedDate = parent.isToday ? null : new Date(month.year, month.mon, parent.day);
                                if (!frame.large)
                                    Plasmoid.configuration.monthView = false;
                            }
                        }
                    }
                }
            }
        }

        Row {
            spacing: 4 * frame.u
            Loader {
                active: frame.showDay
                visible: active
                sourceComponent: DayPage {}
            }
            Loader {
                active: frame.showMonth
                visible: active
                sourceComponent: MonthPage {}
            }
        }
    }
}
