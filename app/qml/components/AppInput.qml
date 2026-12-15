import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

TextField {
    id: root

    property bool compact: false
    property bool monospace: false

    implicitHeight: compact ? 34 : Theme.touchTarget
    leftPadding: 12
    rightPadding: 12
    topPadding: 6
    bottomPadding: 6
    color: root.enabled ? Theme.inkPrimary : Theme.inkMuted
    placeholderTextColor: Theme.inkMuted
    selectionColor: Theme.accentSoft
    selectedTextColor: Theme.accentPrimary
    font.family: root.monospace ? Theme.fontMono : Theme.fontSans
    font.pixelSize: compact ? Theme.textTable : Theme.textBase
    verticalAlignment: Text.AlignVCenter

    background: Item {
        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: Theme.radiusMd + 2
            color: "transparent"
            border.width: 2
            border.color: Theme.accentSoft
            visible: root.activeFocus
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusMd
            color: root.enabled ? Theme.surface : Theme.surfaceSubtle
            border.width: 1
            border.color: root.activeFocus ? Theme.accentPrimary : Theme.borderStrong

            Behavior on border.color {
                ColorAnimation { duration: Theme.motionFast }
            }
        }
    }
}
