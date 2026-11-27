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
    title: AppController.paired
        ? qsTr("FaceSentinel · %1 (%2)").arg(AppController.deviceCode).arg(AppController.deviceDirection)
        : (AppController.instanceId.length > 0
            ? qsTr("FaceSentinel · 门禁终端 [%1]").arg(AppController.instanceId)
            : qsTr("FaceSentinel · 边缘门禁终端"))
    color: Theme.bgPrimary

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 250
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
                    text: AppController.paired
                        ? qsTr("v%1 · %2 (%3)").arg(AppController.appVersion).arg(AppController.deviceCode).arg(AppController.deviceDirection)
                        : qsTr("v%1 · 未配对终端").arg(AppController.appVersion)
                    color: AppController.paired ? Theme.accent : Theme.warning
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
                    text: qsTr("设备配对与门禁")
                    badgeText: AppController.paired ? (AppController.hubOnline ? "在线" : "离线") : "待配对"
                    active: window.currentTabIndex === 1
                    onClicked: window.currentTabIndex = 1
                }

                NavButton {
                    text: qsTr("本地底库与队列")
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
                            text: qsTr("网络: %1 · MQTT: %2")
                                .arg(AppController.hubOnline ? qsTr("在线") : qsTr("离线自治"))
                                .arg(AppController.mqttConnected ? qsTr("已连接") : qsTr("断开"))
                            color: AppController.hubOnline ? Theme.success : Theme.warning
                            font.pixelSize: 11
                        }

                        Label {
                            text: qsTr("门禁: %1").arg(AppController.doorStatusText)
                            color: AppController.doorAlarmActive
                                ? Theme.danger
                                : (AppController.doorUnlocked ? Theme.success : Theme.textSecondary)
                            font.pixelSize: 11
                        }

                        Label {
                            text: qsTr("CPU 温度: %1 · 待传日志: %2")
                                .arg(AppController.boardTempText)
                                .arg(AppController.pendingOutboxCount)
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
            DeviceView {}
            RecordsView {}
        }
    }
}
