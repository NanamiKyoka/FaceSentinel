import QtQuick
import QtQuick.Layouts
import FaceSentinel.UI

Rectangle {
    id: root

    property bool vertical: false

    implicitWidth: vertical ? 1 : 1
    implicitHeight: vertical ? 1 : 1
    Layout.fillWidth: !vertical
    Layout.fillHeight: vertical
    Layout.preferredWidth: vertical ? 1 : -1
    Layout.preferredHeight: vertical ? -1 : 1
    color: Theme.borderSubtle
}
