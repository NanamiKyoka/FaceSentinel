import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    RowLayout {
        anchors.fill: parent
        spacing: Theme.spaceMd

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusLg
            color: Theme.bgSurface
            border.width: 1
            border.color: Theme.border

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceLg
                spacing: Theme.spaceMd

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("设备身份、中心接入与增量同步")
                        color: Theme.textPrimary
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }

                    Item { Layout.fillWidth: true }

                    StatusBadge {
                        label: AppController.paired
                            ? (AppController.hubOnline ? qsTr("中心在线") : qsTr("离线自治"))
                            : qsTr("未配对")
                        tone: AppController.paired
                            ? (AppController.hubOnline ? Theme.success : Theme.warning)
                            : Theme.danger
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    visible: !AppController.paired
                    implicitHeight: pairCol.implicitHeight + Theme.spaceLg
                    radius: Theme.radiusMd
                    color: Theme.bgElevated
                    border.width: 1
                    border.color: Theme.warning

                    ColumnLayout {
                        id: pairCol
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: Theme.spaceSm

                        Label {
                            text: qsTr("请在中心 Web 管理端输入以下 6 位配对码完成设备绑定")
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Label {
                            text: AppController.pairingCode.length > 0 ? AppController.pairingCode : qsTr("申请中...")
                            color: Theme.warning
                            font.pixelSize: 34
                            font.weight: Font.Bold
                            font.letterSpacing: 6
                        }

                        Button {
                            text: qsTr("重新申请配对码")
                            onClicked: AppController.requestPairing()
                        }
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: Theme.spaceMd
                    rowSpacing: Theme.spaceSm

                    Label { text: qsTr("硬件指纹 (hw_uid)"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Label { text: AppController.hwUid; color: Theme.textPrimary; font.pixelSize: 13; elide: Text.ElideMiddle; Layout.fillWidth: true }

                    Label { text: qsTr("逻辑设备编号"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Label { text: qsTr("%1 (%2)").arg(AppController.deviceCode).arg(AppController.deviceDirection); color: Theme.accent; font.pixelSize: 13; font.weight: Font.Medium }

                    Label { text: qsTr("同步状态"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Label { text: AppController.syncStatusText; color: Theme.textPrimary; font.pixelSize: 13; Layout.fillWidth: true }

                    Label { text: qsTr("本地游标 (sync_seq)"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Label { text: qsTr("%1 · 已缓存 %2 人 · 待传队列 %3 条").arg(AppController.lastSyncSeq).arg(AppController.personCount).arg(AppController.pendingOutboxCount); color: Theme.textPrimary; font.pixelSize: 13 }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                }

                Label {
                    text: qsTr("中心服务器配置")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: Theme.spaceSm
                    rowSpacing: Theme.spaceSm

                    Label { text: qsTr("Hub 地址"); color: Theme.textSecondary; font.pixelSize: 13 }
                    TextField {
                        id: hubUrlField
                        Layout.fillWidth: true
                        text: AppController.hubUrl
                    }

                    Label { text: qsTr("MQTT Broker"); color: Theme.textSecondary; font.pixelSize: 13 }
                    TextField {
                        id: mqttField
                        Layout.fillWidth: true
                        text: AppController.mqttBroker
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    Button {
                        text: qsTr("保存地址")
                        onClicked: {
                            AppController.hubUrl = hubUrlField.text
                            AppController.mqttBroker = mqttField.text
                        }
                    }

                    Button {
                        text: qsTr("立即增量同步")
                        enabled: AppController.paired
                        onClicked: AppController.syncNow()
                    }

                    Button {
                        text: qsTr("立即补传日志")
                        enabled: AppController.paired
                        onClicked: AppController.flushOutboxNow()
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("解绑重置")
                        enabled: AppController.paired
                        onClicked: AppController.unpairAndReset()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                }

                Label {
                    text: qsTr("识别阈值与冷却策略 (支持中心远程下发并持久化)")
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: Theme.spaceSm
                    rowSpacing: 4

                    Label { text: qsTr("活体阈值"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Slider {
                        Layout.fillWidth: true
                        from: 0.20
                        to: 0.95
                        stepSize: 0.01
                        value: AppController.livenessThreshold
                        onMoved: AppController.livenessThreshold = value
                    }
                    Label {
                        text: Number(AppController.livenessThreshold).toFixed(2)
                        color: Theme.accent
                        font.pixelSize: 13
                    }

                    Label { text: qsTr("比对阈值"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Slider {
                        Layout.fillWidth: true
                        from: 0.20
                        to: 0.85
                        stepSize: 0.01
                        value: AppController.matchThreshold
                        onMoved: AppController.matchThreshold = value
                    }
                    Label {
                        text: Number(AppController.matchThreshold).toFixed(3)
                        color: Theme.accent
                        font.pixelSize: 13
                    }

                    Label { text: qsTr("通行冷却"); color: Theme.textSecondary; font.pixelSize: 13 }
                    Slider {
                        Layout.fillWidth: true
                        from: 1
                        to: 60
                        stepSize: 1
                        value: AppController.cooldownSec
                        onMoved: AppController.cooldownSec = Math.round(value)
                    }
                    Label {
                        text: qsTr("%1 秒").arg(AppController.cooldownSec)
                        color: Theme.accent
                        font.pixelSize: 13
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }

        Rectangle {
            Layout.preferredWidth: 340
            Layout.fillHeight: true
            radius: Theme.radiusLg
            color: Theme.bgSurface
            border.width: 1
            border.color: Theme.border

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceLg
                spacing: Theme.spaceMd

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("门禁硬件与模拟联动")
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Item { Layout.fillWidth: true }

                    StatusBadge {
                        label: AppController.hardwareGpioMode ? qsTr("GPIO 模式") : qsTr("仿真模式")
                        tone: Theme.accent
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: doorBox.implicitHeight + Theme.spaceLg
                    radius: Theme.radiusMd
                    color: Theme.bgElevated
                    border.width: 1
                    border.color: AppController.doorAlarmActive
                        ? Theme.danger
                        : (AppController.doorUnlocked ? Theme.success : Theme.border)

                    ColumnLayout {
                        id: doorBox
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: 6

                        Label {
                            text: AppController.doorStatusText
                            color: AppController.doorAlarmActive
                                ? Theme.danger
                                : (AppController.doorUnlocked ? Theme.success : Theme.textPrimary)
                            font.pixelSize: 18
                            font.weight: Font.Bold
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("最近动作: %1").arg(AppController.doorLastReason)
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        Label {
                            text: qsTr("门磁传感: %1").arg(AppController.doorOpen ? qsTr("门已打开 (超时10秒将告警)") : qsTr("门已闭合"))
                            color: AppController.doorOpen ? Theme.warning : Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }

                Button {
                    Layout.fillWidth: true
                    text: qsTr("模拟管理员开锁 (3秒)")
                    onClicked: AppController.remoteTestUnlock()
                }

                Button {
                    Layout.fillWidth: true
                    text: qsTr("触发室内出门按钮")
                    onClicked: AppController.triggerExitButton()
                }

                Button {
                    Layout.fillWidth: true
                    text: AppController.doorOpen ? qsTr("模拟关门 (门磁闭合)") : qsTr("模拟推门不关 (测试门超时告警)")
                    onClicked: AppController.simulateDoorOpen(!AppController.doorOpen)
                }

                Item { Layout.fillHeight: true }
            }
        }
    }
}
