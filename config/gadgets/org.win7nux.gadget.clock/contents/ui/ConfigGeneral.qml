// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    property alias cfg_clockName: nameField.text
    property alias cfg_showSecondHand: secondBox.checked
    property int cfg_face

    Kirigami.FormLayout {
        QQC2.ComboBox {
            Kirigami.FormData.label: i18n("Clock face:")
            model: [i18n("Glass"), i18n("Night"), i18n("Classic")]
            currentIndex: cfg_face
            onActivated: index => cfg_face = index
        }
        QQC2.TextField {
            id: nameField
            Kirigami.FormData.label: i18n("Clock name:")
            maximumLength: 16
        }
        QQC2.CheckBox {
            id: secondBox
            text: i18n("Show the second hand")
        }
    }
}
