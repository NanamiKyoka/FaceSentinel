import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

ApplicationWindow {
    id: window

    property int currentTabIndex: 0
    readonly property bool compactGateMode: AppController.kioskMode || width < 680 || height < 560

    width: AppController.kioskMode ? 320 : 1280
    height: AppController.kioskMode ? 480 : 720
    visibility: AppController.kioskMode ? Window.FullScreen : Window.AutomaticVisibility
    visible: true
    title: AppController.paired
        ? qsTr("FaceSentinel · %1 (%2)").arg(AppController.deviceCode).arg(AppController.deviceDirection)
        : (AppController.instanceId.length > 0
            ? qsTr("FaceSentinel · 门禁终端 [%1]").arg(AppController.instanceId)
            : qsTr("FaceSentinel · 边缘门禁终端"))
    color: Theme.bgPrimary
    font.family: "Inter"
    font.hintingPreference: Font.PreferFullHinting

    GateView {
        anchors.fill: parent
        visible: window.compactGateMode
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 20
        visible: !window.compactGateMode

        NeuPanel {
            Layout.preferredWidth: 256
            Layout.fillHeight: true
            radius: Theme.radiusLg

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                Label {
                    text: qsTr("FaceSentinel")
                    color: Theme.textPrimary
                    font.pixelSize: 21
                    font.weight: Font.Bold
                }

                Label {
                    text: AppController.paired
                        ? qsTr("v%1 · %2 (%3)").arg(AppController.appVersion).arg(AppController.deviceCode).arg(AppController.deviceDirection)
                        : qsTr("v%1 · 未配对终端").arg(AppController.appVersion)
                    color: AppController.paired ? Theme.accent : Theme.warning
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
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

                NeuWell {
                    Layout.fillWidth: true
                    implicitHeight: envCol.implicitHeight + Theme.spaceMd
                    radius: Theme.radiusMd

                    ColumnLayout {
                        id: envCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 5

                        Label {
                            Layout.fillWidth: true
                            text: AppController.platformLabel
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        Label {
                            text: qsTr("网络: %1 · MQTT: %2")
                                .arg(AppController.hubOnline ? qsTr("在线") : qsTr("离线自治"))
                                .arg(AppController.mqttConnected ? qsTr("已连接") : qsTr("断开"))
                            color: AppController.hubOnline ? Theme.success : Theme.warning
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }

                        Label {
                            text: qsTr("门禁: %1").arg(AppController.doorStatusText)
                            color: AppController.doorAlarmActive
                                ? Theme.danger
                                : (AppController.doorUnlocked ? Theme.success : Theme.textBody)
                            font.pixelSize: 11
                        }

                        Label {
                            text: qsTr("CPU 温度: %1 · 待传: %2")
                                .arg(AppController.boardTempText)
                                .arg(AppController.pendingOutboxCount)
                            color: Theme.textSecondary
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: window.currentTabIndex

            MonitorView {}
            DeviceView {}
            RecordsView {}
        }
    }

    Rectangle {
        anchors.fill: parent
        z: 999
        color: "#000000"
        visible: AppController.screenOff

        ColumnLayout {
            anchors.centerIn: parent
            spacing: 8

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("智能熄屏待机中")
                color: "#94A3B8"
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("靠近摄像头或轻触屏幕唤醒")
                color: "#475569"
                font.pixelSize: 12
            }
        }

        MouseArea {
            anchors.fill: parent
            onPressed: AppController.wakeScreen()
        }
    }
}
