import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import FaceSentinel.UI

Button {
    id: root

    property bool active: false
    property bool collapsed: false
    property string badgeText: ""
    property string iconGlyph: "•"

    implicitHeight: Theme.touchTarget
    Layout.fillWidth: true
    padding: 0
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.active
            ? Theme.surfaceSubtle
            : (root.hovered || root.down ? Theme.surfaceHover : "transparent")
        border.width: root.active ? 1 : 0
        border.color: root.active ? Theme.borderSubtle : "transparent"

        Behavior on color {
            ColorAnimation { duration: Theme.motionFast }
        }

        Rectangle {
            visible: root.active
            width: 3
            height: 18
            radius: 1.5
            anchors.left: parent.left
            anchors.leftMargin: 3
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.accentPrimary
        }
    }

    contentItem: RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.collapsed ? 0 : 12
        anchors.rightMargin: root.collapsed ? 0 : 10
        spacing: Theme.spaceSm

        Item {
            Layout.preferredWidth: root.collapsed ? parent.width : 18
            Layout.preferredHeight: 18
            Layout.alignment: Qt.AlignVCenter

            Label {
                anchors.centerIn: parent
                text: root.iconGlyph
                color: root.active ? Theme.accentPrimary : Theme.inkSecondary
                font.family: Theme.fontMono
                font.pixelSize: 13
                font.weight: root.active ? Font.Bold : Font.Medium
            }
        }

        Label {
            visible: !root.collapsed
            Layout.fillWidth: true
            text: root.text
            color: root.active ? Theme.inkPrimary : Theme.inkSecondary
            font.family: Theme.fontSans
            font.pixelSize: Theme.textBase
            font.weight: root.active ? Font.DemiBold : Font.Medium
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        Rectangle {
            visible: !root.collapsed && root.badgeText.length > 0
            implicitWidth: Math.max(22, badgeLbl.implicitWidth + 10)
            implicitHeight: 20
            radius: Theme.radiusSm
            color: root.active ? Theme.accentSoft : Theme.surface
            border.width: 1
            border.color: root.active ? Qt.rgba(Theme.accentPrimary.r, Theme.accentPrimary.g, Theme.accentPrimary.b, 0.24) : Theme.borderSubtle

            Label {
                id: badgeLbl
                anchors.centerIn: parent
                text: root.badgeText
                color: root.active ? Theme.accentPrimary : Theme.inkSecondary
                font.family: Theme.fontMono
                font.pixelSize: 11
                font.weight: Font.Medium
            }
        }
    }
}
