import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

Button {
    id: root

    property bool primary: false
    property bool danger: false
    property bool active: false
    property int radius: Theme.radiusSm

    implicitHeight: 40
    implicitWidth: Math.max(96, labelItem.implicitWidth + 32)
    padding: 0

    background: Item {
        id: bgItem
        readonly property bool isPressed: root.down || root.active

        // Raised outer shadows (disabled when pressed or disabled)
        Rectangle {
            visible: root.enabled && !bgItem.isPressed
            x: -3
            y: -3
            width: parent.width + 1
            height: parent.height + 1
            radius: root.radius + 1
            color: Qt.rgba(1, 1, 1, 0.78)
        }
        Rectangle {
            visible: root.enabled && !bgItem.isPressed
            x: 3
            y: 3
            width: parent.width + 1
            height: parent.height + 1
            radius: root.radius + 1
            color: root.primary
                ? Qt.rgba(0.310, 0.275, 0.898, 0.36)
                : Qt.rgba(0.639, 0.694, 0.776, 0.62)
        }

        // Bottom-right highlight rim for inset state
        Rectangle {
            visible: bgItem.isPressed && !root.primary
            x: 1.5
            y: 1.5
            width: parent.width
            height: parent.height
            radius: root.radius
            color: Qt.rgba(1, 1, 1, 0.88)
        }

        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: {
                if (!root.enabled) {
                    return Theme.bgInset
                }
                if (root.primary) {
                    return root.down ? "#4338CA" : (root.hovered ? "#5B53EB" : Theme.accent)
                }
                if (bgItem.isPressed) {
                    return Theme.bgInset
                }
                return root.hovered ? Theme.bgElevated : Theme.bgSurface
            }
            border.width: 1
            border.color: {
                if (!root.enabled) {
                    return Theme.border
                }
                if (root.primary) {
                    return Qt.rgba(1, 1, 1, 0.28)
                }
                if (bgItem.isPressed) {
                    return Qt.rgba(0.639, 0.694, 0.776, 0.55)
                }
                return Theme.borderHighlight
            }
        }
    }

    contentItem: Label {
        id: labelItem
        text: root.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        font.pixelSize: 13
        font.weight: (root.primary || root.active || root.danger) ? Font.DemiBold : Font.Medium
        color: {
            if (!root.enabled) {
                return Theme.textMuted
            }
            if (root.primary) {
                return Theme.accentFg
            }
            if (root.danger) {
                return Theme.danger
            }
            if (root.active) {
                return Theme.accent
            }
            return Theme.textBody
        }
    }
}
