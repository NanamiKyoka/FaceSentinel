import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

TextField {
    id: root

    implicitHeight: 40
    leftPadding: 14
    rightPadding: 14
    topPadding: 8
    bottomPadding: 8
    color: Theme.textPrimary
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accentMuted
    selectedTextColor: Theme.accent
    font.pixelSize: 13
    verticalAlignment: Text.AlignVCenter

    background: Item {
        Rectangle {
            x: 1.5
            y: 1.5
            width: parent.width
            height: parent.height
            radius: Theme.radiusSm
            color: Qt.rgba(1, 1, 1, 0.88)
        }
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusSm
            border.width: root.activeFocus ? 1.5 : 1
            border.color: root.activeFocus ? Theme.accent : Qt.rgba(0.639, 0.694, 0.776, 0.52)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.bgInsetTop }
                GradientStop { position: 0.25; color: Theme.bgInset }
                GradientStop { position: 1.0; color: Theme.bgInsetBottom }
            }
        }
    }
}
