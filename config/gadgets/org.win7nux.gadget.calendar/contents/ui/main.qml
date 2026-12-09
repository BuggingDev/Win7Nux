/*
    Win7Nux Calendar gadget: a day page and a month view (click to switch);
    the larger size shows both. Drawn in QML, names from the locale.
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
        sizeToggle: true
        bodyWidth: (large ? 262 : 130) * u
        bodyHeight: 132 * u

        readonly property date today: clock.dateTime
        property date shown: today      // the month (or day) on screen
        readonly property bool showMonth: large || Plasmoid.configuration.monthView
        readonly property bool showDay: large || !Plasmoid.configuration.monthView
        readonly property var loc: Qt.locale()

        component Paper: Rectangle {
            radius: 4 * frame.u
            border.color: "#7a8a9a"
            gradient: Gradient {
                GradientStop { position: 0; color: "#ffffff" }
                GradientStop { position: 1; color: "#e4ecf4" }
            }
        }

        Row {
            spacing: 2 * frame.u
            // ---------------------------------------------------- day page
            Paper {
                visible: frame.showDay
                width: 130 * frame.u
                height: 132 * frame.u
                Rectangle {
                    id: band
                    width: parent.width; height: 24 * frame.u
                    radius: 4 * frame.u
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#6f9fd8" }
                        GradientStop { position: 1; color: "#2f5f9f" }
                    }
                    Text {
                        anchors.centerIn: parent
                        text: frame.loc.toString(frame.shown, "dddd")
                        color: "white"; font.pixelSize: 12 * frame.u; font.bold: true
                    }
                }
                Text {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: 6 * frame.u
                    text: frame.shown.getDate()
                    color: "#1a3050"; font.pixelSize: 58 * frame.u; font.bold: true
                }
                Text {
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 6 * frame.u
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: frame.loc.toString(frame.shown, "MMMM yyyy")
                    color: "#3a5070"; font.pixelSize: 11 * frame.u
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !frame.large
                    onClicked: Plasmoid.configuration.monthView = true
                }
            }
            // -------------------------------------------------- month view
            Paper {
                id: month
                visible: frame.showMonth
                width: 130 * frame.u
                height: 132 * frame.u
                readonly property int year: frame.shown.getFullYear()
                readonly property int mon: frame.shown.getMonth()
                readonly property int first: (new Date(year, mon, 1).getDay() - frame.loc.firstDayOfWeek + 7) % 7
                readonly property int days: new Date(year, mon + 1, 0).getDate()

                function step(n) { frame.shown = new Date(year, mon + n, 1); }

                Text {
                    id: title
                    y: 4 * frame.u
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: frame.loc.toString(frame.shown, "MMMM yyyy")
                    color: "#1a3050"; font.pixelSize: 11 * frame.u; font.bold: true
                }
                Repeater {
                    model: [-1, 1]
                    Text {
                        required property int modelData
                        x: modelData < 0 ? 6 * frame.u : parent.width - width - 6 * frame.u
                        y: 2 * frame.u
                        text: modelData < 0 ? "◂" : "▸"
                        color: arrow.containsMouse ? "#2f6fd0" : "#4a6080"
                        font.pixelSize: 14 * frame.u
                        MouseArea { id: arrow; anchors.fill: parent; anchors.margins: -4 * frame.u; hoverEnabled: true; onClicked: month.step(parent.modelData) }
                    }
                }
                Grid {
                    x: 5 * frame.u; y: 22 * frame.u
                    columns: 7
                    Repeater {
                        model: 7
                        Text {
                            required property int index
                            width: 17 * frame.u; height: 14 * frame.u
                            horizontalAlignment: Text.AlignHCenter
                            text: frame.loc.dayName((index + frame.loc.firstDayOfWeek) % 7, Locale.NarrowFormat)
                            color: "#5a7090"; font.pixelSize: 9 * frame.u
                        }
                    }
                    Repeater {
                        model: 42
                        Item {
                            required property int index
                            readonly property int day: index - month.first + 1
                            readonly property bool inMonth: day >= 1 && day <= month.days
                            readonly property bool isToday: inMonth && day === frame.today.getDate()
                                && month.mon === frame.today.getMonth() && month.year === frame.today.getFullYear()
                            width: 17 * frame.u; height: 15 * frame.u
                            Rectangle {
                                anchors.fill: parent; anchors.margins: frame.u
                                radius: 2 * frame.u
                                visible: parent.isToday || cell.containsMouse && parent.inMonth
                                color: parent.isToday ? "#3070c8" : "#d0e4f8"
                            }
                            Text {
                                anchors.centerIn: parent
                                text: parent.inMonth ? parent.day : ""
                                color: parent.isToday ? "white" : "#1a3050"
                                font.pixelSize: 9 * frame.u
                            }
                            MouseArea {
                                id: cell
                                anchors.fill: parent; hoverEnabled: true
                                enabled: parent.inMonth
                                onClicked: {
                                    frame.shown = new Date(month.year, month.mon, parent.day);
                                    if (!frame.large)
                                        Plasmoid.configuration.monthView = false;
                                }
                            }
                        }
                    }
                }
            }
        }
        // back to today once a day has passed
        onTodayChanged: if (today.getDate() !== shown.getDate() && Math.abs(today - shown) < 2 * 86400000) shown = today
    }
}
