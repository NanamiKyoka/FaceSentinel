import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

Slider {
    id: root

    implicitWidth: 200
    implicitHeight: Theme.touchTarget

    background: Item {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 4

        Rectangle {
            anchors.fill: parent
            radius: 2
            color: Theme.surfaceSubtle
            border.width: 1
            border.color: Theme.borderSubtle
        }

        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: root.enabled ? Theme.accentPrimary : Theme.inkMuted
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 18
        height: 18
        radius: Theme.radiusSm
        color: root.pressed ? Theme.surfaceSubtle : Theme.surface
        border.width: 1.5
        border.color: root.enabled
            ? (root.pressed || root.hovered || root.activeFocus ? Theme.accentPrimary : Theme.borderStrong)
            : Theme.borderSubtle

        Behavior on border.color {
            ColorAnimation { duration: Theme.motionFast }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 4
            height: 8
            radius: 1
            color: root.enabled ? Theme.accentPrimary : Theme.inkMuted
        }
    }
}
