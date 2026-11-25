import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Rectangle {
    id: root

    property string label: ""
    property color tone: Theme.success

    implicitWidth: badgeRow.implicitWidth + 18
    implicitHeight: 26
    radius: 13
    color: Qt.rgba(tone.r, tone.g, tone.b, 0.14)
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.45)

    RowLayout {
        id: badgeRow
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: root.tone
        }

        Label {
            text: root.label
            color: root.tone
            font.pixelSize: 12
            font.weight: Font.Medium
        }
    }
}
