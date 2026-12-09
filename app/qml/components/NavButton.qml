import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import FaceSentinel.UI

Button {
    id: root

    property bool active: false
    property string badgeText: ""

    implicitHeight: 44
    Layout.fillWidth: true
    checkable: false

    background: Item {
        // Subtle raised state on hover (when not active)
        Rectangle {
            visible: !root.active && root.hovered
            x: -3
            y: -3
            width: parent.width + 1
            height: parent.height + 1
            radius: Theme.radiusMd + 1
            color: Qt.rgba(1, 1, 1, 0.78)
        }
        Rectangle {
            visible: !root.active && root.hovered
            x: 3
            y: 3
            width: parent.width + 1
            height: parent.height + 1
            radius: Theme.radiusMd + 1
            color: Qt.rgba(0.639, 0.694, 0.776, 0.52)
        }

        // Bottom-right white bevel highlight when active (inset)
        Rectangle {
            visible: root.active
            x: 1.5
            y: 1.5
            width: parent.width
            height: parent.height
            radius: Theme.radiusMd
            color: Qt.rgba(1, 1, 1, 0.88)
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusMd
            color: root.active ? Theme.bgInset : (root.hovered ? Theme.bgSurface : "transparent")
            border.width: root.active || root.hovered ? 1 : 0
            border.color: root.active
                ? Qt.rgba(0.639, 0.694, 0.776, 0.5)
                : Theme.borderHighlight
            gradient: root.active ? activeInsetGrad : null

            Gradient {
                id: activeInsetGrad
                GradientStop { position: 0.0; color: Theme.bgInsetTop }
                GradientStop { position: 0.25; color: Theme.bgInset }
                GradientStop { position: 1.0; color: Theme.bgInsetBottom }
            }
        }
    }

    contentItem: RowLayout {
        spacing: Theme.spaceSm

        // Indicator dot (only active state uses #4F46E5)
        Item {
            Layout.preferredWidth: 14
            Layout.preferredHeight: 14

            Rectangle {
                anchors.centerIn: parent
                width: 14
                height: 14
                radius: 7
                visible: root.active
                color: Theme.accentMuted
            }

            Rectangle {
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: root.active ? Theme.accent : Theme.shadow
            }
        }

        Label {
            Layout.fillWidth: true
            text: root.text
            color: root.active ? Theme.accent : Theme.textBody
            font.pixelSize: 14
            font.weight: root.active ? Font.DemiBold : Font.Medium
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        Rectangle {
            visible: root.badgeText.length > 0
            implicitWidth: badgeLbl.implicitWidth + 14
            implicitHeight: 22
            radius: 11
            color: root.active ? Theme.accentMuted : Theme.bgInset
            border.width: 1
            border.color: root.active ? Qt.rgba(0.310, 0.275, 0.898, 0.28) : Qt.rgba(0.639, 0.694, 0.776, 0.45)

            Label {
                id: badgeLbl
                anchors.centerIn: parent
                text: root.badgeText
                color: root.active ? Theme.accent : Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
        }
    }
}
