// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQC

KCM.SimpleKCM {
    property alias cfg_message: messageBox.text
    property alias cfg_accent: accentButton.color

    Kirigami.FormLayout {
        QQC2.TextArea {
            id: messageBox
            Kirigami.FormData.label: i18n("Text:")
            Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            wrapMode: TextEdit.Wrap
        }
        KQC.ColorButton {
            id: accentButton
            Kirigami.FormData.label: i18n("Accent:")
            dialogTitle: i18n("Accent color")
            showAlphaChannel: false
        }
    }
}
