import QtQuick
import FaceSentinel.UI

Item {
    id: root

    property int radius: Theme.radiusMd
    property bool darkWell: false
    property color borderColor: darkWell ? Theme.border : Qt.rgba(0.639, 0.694, 0.776, 0.48)
    property int borderWidth: 1
    property bool clipContent: false

    default property alias content: container.data

    // Bottom-right inner rim highlight
    Rectangle {
        x: 1.5
        y: 1.5
        width: root.width
        height: root.height
        radius: root.radius
        color: Qt.rgba(1, 1, 1, root.darkWell ? 0.65 : 0.88)
    }

    // Top-left recessed cavity
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.darkWell ? Theme.bgCamera : Theme.bgInset
        border.width: root.borderWidth
        border.color: root.borderColor
        clip: root.clipContent

        gradient: root.darkWell ? null : insetGradient

        Gradient {
            id: insetGradient
            GradientStop { position: 0.0; color: Theme.bgInsetTop }
            GradientStop { position: 0.22; color: Theme.bgInset }
            GradientStop { position: 1.0; color: Theme.bgInsetBottom }
        }
    }

    Item {
        id: container
        anchors.fill: parent
        clip: root.clipContent
    }
}
