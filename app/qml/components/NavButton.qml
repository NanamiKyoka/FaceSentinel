import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import FaceSentinel.UI

Button {
    id: root

    property bool active: false
    property string badgeText: ""

    implicitHeight: 42
    Layout.fillWidth: true
    checkable: false

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.active
            ? Theme.accentMuted
            : (root.hovered ? Theme.bgElevated : "transparent")
        border.width: root.active ? 1 : 0
        border.color: Theme.accent
    }

    contentItem: RowLayout {
        spacing: Theme.spaceSm

        Rectangle {
            Layout.preferredWidth: 6
            Layout.preferredHeight: 18
            radius: 3
            color: root.active ? Theme.accent : "transparent"
        }

        Label {
            Layout.fillWidth: true
            text: root.text
            color: root.active ? Theme.textPrimary : Theme.textSecondary
            font.pixelSize: 14
            font.weight: root.active ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        Label {
            visible: root.badgeText.length > 0
            text: root.badgeText
            color: Theme.accent
            font.pixelSize: 12
            font.weight: Font.Medium
        }
    }
}
