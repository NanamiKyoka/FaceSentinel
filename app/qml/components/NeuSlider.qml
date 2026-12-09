import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

Slider {
    id: root

    implicitWidth: 200
    implicitHeight: 28

    background: Item {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 10

        // Bottom-right white highlight rim
        Rectangle {
            x: 1
            y: 1
            width: parent.width
            height: parent.height
            radius: 5
            color: Qt.rgba(1, 1, 1, 0.9)
        }

        // Inset groove
        Rectangle {
            anchors.fill: parent
            radius: 5
            color: Theme.bgInsetTop
            border.width: 1
            border.color: Qt.rgba(0.639, 0.694, 0.776, 0.55)
        }

        // Active #4F46E5 fill bar
        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 5
            color: Theme.accent
        }
    }

    handle: Item {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 22
        height: 22

        Rectangle {
            x: -2
            y: -2
            width: parent.width
            height: parent.height
            radius: 11
            color: Qt.rgba(1, 1, 1, 0.85)
        }
        Rectangle {
            x: 2
            y: 2
            width: parent.width
            height: parent.height
            radius: 11
            color: Qt.rgba(0.639, 0.694, 0.776, 0.7)
        }
        Rectangle {
            anchors.fill: parent
            radius: 11
            color: Theme.bgSurface
            border.width: 1
            border.color: Theme.borderHighlight

            Rectangle {
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: Theme.accent
            }
        }
    }
}
