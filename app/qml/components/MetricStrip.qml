pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Rectangle {
    id: root

    // Each element: { label: string, value: string, meta?: string, tone?: "default" | "success" | "warning" | "danger" | "accent" }
    property var items: []

    implicitHeight: stripRow.implicitHeight
    color: Theme.surface
    radius: Theme.radiusLg
    border.width: 1
    border.color: Theme.borderSubtle

    RowLayout {
        id: stripRow
        anchors.fill: parent
        spacing: 0

        Repeater {
            model: root.items

            delegate: Item {
                id: cell
                required property int index
                required property var modelData

                readonly property string tone: modelData.tone || "default"
                readonly property color valueColor: {
                    switch (tone) {
                    case "success": return Theme.statusSuccess
                    case "warning": return Theme.statusWarning
                    case "danger": return Theme.statusDanger
                    case "accent": return Theme.accentPrimary
                    default: return Theme.inkPrimary
                    }
                }

                Layout.fillWidth: true
                implicitHeight: cellCol.implicitHeight + 24

                HairlineDivider {
                    vertical: true
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    visible: cell.index > 0
                }

                ColumnLayout {
                    id: cellCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 4

                    Label {
                        Layout.fillWidth: true
                        text: cell.modelData.label || ""
                        color: Theme.inkSecondary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.textMeta
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }

                    Label {
                        Layout.fillWidth: true
                        text: cell.modelData.value !== undefined ? String(cell.modelData.value) : "--"
                        color: cell.valueColor
                        font.family: Theme.fontMono
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: (cell.modelData.meta || "").length > 0
                        text: cell.modelData.meta || ""
                        color: Theme.inkMuted
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.textMeta
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
