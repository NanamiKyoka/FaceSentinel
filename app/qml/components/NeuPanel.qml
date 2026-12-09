import QtQuick
import FaceSentinel.UI

Item {
    id: root

    property int radius: Theme.radiusLg
    property color panelColor: Theme.bgSurface
    property color borderColor: Theme.borderHighlight
    property int borderWidth: 1
    property bool raised: true
    property int shadowOffset: 6

    default property alias content: container.data

    // Soft top-left white highlight layers
    Rectangle {
        visible: root.raised
        x: -root.shadowOffset
        y: -root.shadowOffset
        width: root.width + 2
        height: root.height + 2
        radius: root.radius + 2
        color: Qt.rgba(1, 1, 1, 0.28)
    }
    Rectangle {
        visible: root.raised
        x: -root.shadowOffset * 0.65
        y: -root.shadowOffset * 0.65
        width: root.width + 1
        height: root.height + 1
        radius: root.radius + 1
        color: Qt.rgba(1, 1, 1, 0.52)
    }
    Rectangle {
        visible: root.raised
        x: -root.shadowOffset * 0.32
        y: -root.shadowOffset * 0.32
        width: root.width
        height: root.height
        radius: root.radius
        color: Qt.rgba(1, 1, 1, 0.82)
    }

    // Soft bottom-right cool shadow layers (#A3B1C6)
    Rectangle {
        visible: root.raised
        x: root.shadowOffset
        y: root.shadowOffset
        width: root.width + 2
        height: root.height + 2
        radius: root.radius + 2
        color: Qt.rgba(0.639, 0.694, 0.776, 0.18)
    }
    Rectangle {
        visible: root.raised
        x: root.shadowOffset * 0.65
        y: root.shadowOffset * 0.65
        width: root.width + 1
        height: root.height + 1
        radius: root.radius + 1
        color: Qt.rgba(0.639, 0.694, 0.776, 0.34)
    }
    Rectangle {
        visible: root.raised
        x: root.shadowOffset * 0.32
        y: root.shadowOffset * 0.32
        width: root.width
        height: root.height
        radius: root.radius
        color: Qt.rgba(0.639, 0.694, 0.776, 0.56)
    }

    // Main same-color soft plastic face
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.panelColor
        border.width: root.borderWidth
        border.color: root.borderColor
    }

    Item {
        id: container
        anchors.fill: parent
    }
}
