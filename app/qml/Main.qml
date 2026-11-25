import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

ApplicationWindow {
    id: window

    property int currentTabIndex: 0

    width: 1280
    height: 720
    visible: true
    title: qsTr("FaceSentinel · 活体识别与人脸比对终端")
    color: Theme.bgPrimary

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 240
            Layout.fillHeight: true
            color: Theme.bgSurface

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                Label {
                    text: qsTr("FaceSentinel")
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.Bold
                }

                Label {
                    text: qsTr("v%1 · 边缘人脸卫士").arg(AppController.appVersion)
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                    Layout.topMargin: Theme.spaceSm
                    Layout.bottomMargin: Theme.spaceSm
                }

                NavButton {
                    text: qsTr("实时识别监控")
                    active: window.currentTabIndex === 0
                    onClicked: window.currentTabIndex = 0
                }

                NavButton {
                    text: qsTr("人员建档入库")
                    active: window.currentTabIndex === 1
                    onClicked: window.currentTabIndex = 1
                }

                NavButton {
                    text: qsTr("底库与日志")
                    badgeText: String(AppController.personCount)
                    active: window.currentTabIndex === 2
                    onClicked: window.currentTabIndex = 2
                }

                Item {
                    Layout.fillHeight: true
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: envCol.implicitHeight + Theme.spaceMd
                    radius: Theme.radiusMd
                    color: Theme.bgElevated
                    border.width: 1
                    border.color: Theme.border

                    ColumnLayout {
                        id: envCol
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm
                        spacing: 4

                        Label {
                            Layout.fillWidth: true
                            text: AppController.platformLabel
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Label {
                            text: qsTr("SQLite: %1").arg(AppController.dbReady ? qsTr("正常") : qsTr("异常"))
                            color: AppController.dbReady ? Theme.success : Theme.danger
                            font.pixelSize: 11
                        }

                        Label {
                            text: qsTr("CPU 温度: %1").arg(AppController.boardTempText)
                            color: Theme.textSecondary
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            color: Theme.border
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.spaceLg
            currentIndex: window.currentTabIndex

            MonitorView {}
            EnrollView {}
            RecordsView {}
        }
    }
}
