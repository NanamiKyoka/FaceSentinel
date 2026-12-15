import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property bool open: false
    property string title: ""
    property string subtitle: ""
    property bool hasFooter: false

    default property alias content: bodyContainer.data
    property alias footer: footerContainer.data

    anchors.fill: parent
    z: 900
    visible: open || drawerPanel.x < root.width

    signal closed()

    function close() {
        open = false
        closed()
    }

    onOpenChanged: {
        if (open) {
            drawerPanel.forceActiveFocus()
        }
    }

    Keys.onEscapePressed: root.close()

    Rectangle {
        anchors.fill: parent
        color: Theme.backdropInk
        opacity: root.open ? 1.0 : 0.0

        Behavior on opacity {
            NumberAnimation { duration: Theme.motionStandard; easing.type: Easing.OutCubic }
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.open
            onClicked: root.close()
        }
    }

    Rectangle {
        id: drawerPanel
        width: Math.min(Theme.drawerWidth, Math.max(320, root.width - 48))
        height: root.height
        x: root.open ? (root.width - width) : root.width
        color: Theme.surface

        Behavior on x {
            NumberAnimation { duration: Theme.motionStandard; easing.type: Easing.OutCubic }
        }

        MouseArea {
            anchors.fill: parent
            onPressed: function(mouse) { mouse.accepted = true }
        }

        HairlineDivider {
            vertical: true
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            color: Theme.borderStrong
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 1
            spacing: 0

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 60

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 16
                    spacing: Theme.spaceSm

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            Layout.fillWidth: true
                            text: root.title
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: root.subtitle.length > 0
                            text: root.subtitle
                            color: Theme.inkSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                            elide: Text.ElideRight
                        }
                    }

                    AppButton {
                        text: qsTr("关闭")
                        variant: "ghost"
                        compact: true
                        onClicked: root.close()
                    }
                }
            }

            HairlineDivider {}

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: bodyContainer.implicitHeight + 40

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                ColumnLayout {
                    id: bodyContainer
                    width: parent.width - 40
                    x: 20
                    y: 20
                    spacing: Theme.spaceMd
                }
            }

            HairlineDivider {
                visible: root.hasFooter
            }

            Item {
                id: footerContainer
                Layout.fillWidth: true
                Layout.preferredHeight: root.hasFooter ? Math.max(60, implicitHeight) : 0
                visible: root.hasFooter
            }
        }
    }
}
