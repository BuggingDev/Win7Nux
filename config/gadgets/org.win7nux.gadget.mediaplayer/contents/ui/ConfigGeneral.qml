// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    property alias cfg_showLyrics: lyricsBox.checked

    Kirigami.FormLayout {
        QQC2.CheckBox {
            id: lyricsBox
            Kirigami.FormData.label: i18n("Lyrics:")
            text: i18n("Show the line being sung")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            text: i18n("The lyrics come from LRCLIB (lrclib.net). To find them, the title, artist, album and length of each track are sent there.")
        }
    }
}
