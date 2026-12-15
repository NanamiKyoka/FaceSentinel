import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property bool confirmUnpairOpen: false

    Flickable {
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: mainRow.implicitHeight

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        RowLayout {
            id: mainRow
            width: Math.min(1280, parent.width)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.spaceMd

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: leftCol.implicitHeight + 48
                radius: Theme.radiusLg
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                ColumnLayout {
                    id: leftCol
                    anchors.fill: parent
                    anchors.margins: Theme.spaceLg
                    spacing: Theme.spaceMd

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("设备身份、中心接入与增量同步")
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.textTitle
                            font.weight: Font.DemiBold
                        }

                        Item { Layout.fillWidth: true }

                        StatusBadge {
                            label: AppController.paired
                                ? (AppController.hubOnline ? qsTr("中心在线") : qsTr("离线自治"))
                                : qsTr("未配对")
                            variant: AppController.paired
                                ? (AppController.hubOnline ? "success" : "warning")
                                : "danger"
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        visible: !AppController.paired
                        implicitHeight: pairCol.implicitHeight + 32
                        radius: Theme.radiusMd
                        color: Theme.statusWarningBg
                        border.width: 1
                        border.color: Theme.statusWarningBorder

                        ColumnLayout {
                            id: pairCol
                            anchors.fill: parent
                            anchors.margins: Theme.spaceMd
                            spacing: Theme.spaceSm

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("请在中心 Web 管理端输入以下 6 位配对码完成设备绑定")
                                color: Theme.inkPrimary
                                font.pixelSize: Theme.textTable
                                wrapMode: Text.WordWrap
                            }

                            Label {
                                text: AppController.pairingCode.length > 0 ? AppController.pairingCode : qsTr("申请中...")
                                color: Theme.statusWarning
                                font.family: Theme.fontMono
                                font.pixelSize: 32
                                font.weight: Font.Bold
                                font.letterSpacing: 6
                            }

                            AppButton {
                                text: qsTr("重新申请配对码")
                                variant: "secondary"
                                onClicked: AppController.requestPairing()
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: Theme.spaceLg
                        rowSpacing: 10

                        Label { text: qsTr("硬件指纹 (hw_uid)"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        Label {
                            Layout.fillWidth: true
                            text: AppController.hwUid
                            color: Theme.inkPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                            elide: Text.ElideMiddle
                        }

                        Label { text: qsTr("逻辑设备编号"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("%1 (配置:%2 · 当前:%3)").arg(AppController.deviceCode).arg(AppController.deviceDirection).arg(AppController.activeDirection)
                            color: Theme.accentPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                            font.weight: Font.DemiBold
                        }

                        Label { text: qsTr("同步状态"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        Label {
                            Layout.fillWidth: true
                            text: AppController.syncStatusText
                            color: Theme.inkPrimary
                            font.pixelSize: Theme.textTable
                            wrapMode: Text.WordWrap
                        }

                        Label { text: qsTr("本地游标 (sync_seq)"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("%1 · 缓存 %2 人 · 待传 %3 条")
                                .arg(AppController.lastSyncSeq)
                                .arg(AppController.personCount)
                                .arg(AppController.pendingOutboxCount)
                            color: Theme.inkPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                        }

                        Label { text: qsTr("宿舍宵禁策略"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        Label {
                            Layout.fillWidth: true
                            text: AppController.curfewEnabled
                                ? qsTr("已启用 (%1 ~ %2 · 禁止外出: %3)")
                                    .arg(AppController.curfewStart)
                                    .arg(AppController.curfewEnd)
                                    .arg(AppController.curfewBlockExit ? qsTr("是") : qsTr("否"))
                                : qsTr("未启用")
                            color: Theme.inkPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                        }
                    }

                    HairlineDivider {}

                    Label {
                        text: qsTr("中心服务器配置")
                        color: Theme.inkPrimary
                        font.pixelSize: Theme.textSection
                        font.weight: Font.DemiBold
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: Theme.spaceMd
                        rowSpacing: 10

                        Label { text: qsTr("Hub 地址"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        AppInput {
                            id: hubUrlField
                            Layout.fillWidth: true
                            monospace: true
                            text: AppController.hubUrl
                        }

                        Label { text: qsTr("MQTT Broker"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        AppInput {
                            id: mqttField
                            Layout.fillWidth: true
                            monospace: true
                            text: AppController.mqttBroker
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        AppButton {
                            text: qsTr("保存配置")
                            variant: "primary"
                            onClicked: {
                                AppController.hubUrl = hubUrlField.text
                                AppController.mqttBroker = mqttField.text
                            }
                        }

                        AppButton {
                            text: qsTr("立即增量同步")
                            variant: "secondary"
                            enabled: AppController.paired
                            onClicked: AppController.syncNow()
                        }

                        AppButton {
                            text: qsTr("立即补传日志")
                            variant: "secondary"
                            enabled: AppController.paired
                            onClicked: AppController.flushOutboxNow()
                        }

                        Item { Layout.fillWidth: true }

                        AppButton {
                            text: qsTr("解绑重置")
                            variant: "danger"
                            enabled: AppController.paired
                            onClicked: root.confirmUnpairOpen = true
                        }
                    }

                    HairlineDivider {}

                    Label {
                        text: qsTr("识别阈值与冷却策略（支持中心远程下发并持久化）")
                        color: Theme.inkPrimary
                        font.pixelSize: Theme.textSection
                        font.weight: Font.DemiBold
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: Theme.spaceMd
                        rowSpacing: 4

                        Label { text: qsTr("活体阈值"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        AppSlider {
                            Layout.fillWidth: true
                            from: 0.20
                            to: 0.95
                            stepSize: 0.01
                            value: AppController.livenessThreshold
                            onMoved: AppController.livenessThreshold = value
                        }
                        Label {
                            Layout.preferredWidth: 56
                            horizontalAlignment: Text.AlignRight
                            text: Number(AppController.livenessThreshold).toFixed(2)
                            color: Theme.accentPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                            font.weight: Font.DemiBold
                        }

                        Label { text: qsTr("比对阈值"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        AppSlider {
                            Layout.fillWidth: true
                            from: 0.20
                            to: 0.85
                            stepSize: 0.01
                            value: AppController.matchThreshold
                            onMoved: AppController.matchThreshold = value
                        }
                        Label {
                            Layout.preferredWidth: 56
                            horizontalAlignment: Text.AlignRight
                            text: Number(AppController.matchThreshold).toFixed(3)
                            color: Theme.accentPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                            font.weight: Font.DemiBold
                        }

                        Label { text: qsTr("通行冷却"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                        AppSlider {
                            Layout.fillWidth: true
                            from: 1
                            to: 60
                            stepSize: 1
                            value: AppController.cooldownSec
                            onMoved: AppController.cooldownSec = Math.round(value)
                        }
                        Label {
                            Layout.preferredWidth: 56
                            horizontalAlignment: Text.AlignRight
                            text: qsTr("%1 s").arg(AppController.cooldownSec)
                            color: Theme.accentPrimary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textTable
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 360
                Layout.alignment: Qt.AlignTop
                implicitHeight: doorPanelCol.implicitHeight + 48
                radius: Theme.radiusLg
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                ColumnLayout {
                    id: doorPanelCol
                    anchors.fill: parent
                    anchors.margins: Theme.spaceLg
                    spacing: Theme.spaceMd

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("门禁硬件与模拟联动")
                            color: Theme.inkPrimary
                            font.pixelSize: Theme.textSection
                            font.weight: Font.DemiBold
                        }

                        Item { Layout.fillWidth: true }

                        StatusBadge {
                            label: AppController.hardwareGpioMode ? qsTr("GPIO 模式") : qsTr("仿真模式")
                            variant: "accent"
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: doorBox.implicitHeight + 28
                        radius: Theme.radiusMd
                        color: AppController.doorAlarmActive
                            ? Theme.statusDangerBg
                            : (AppController.doorUnlocked ? Theme.statusSuccessBg : Theme.surfaceSubtle)
                        border.width: 1
                        border.color: AppController.doorAlarmActive
                            ? Theme.statusDangerBorder
                            : (AppController.doorUnlocked ? Theme.statusSuccessBorder : Theme.borderSubtle)

                        ColumnLayout {
                            id: doorBox
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 6

                            Label {
                                text: AppController.doorStatusText
                                color: AppController.doorAlarmActive
                                    ? Theme.statusDanger
                                    : (AppController.doorUnlocked ? Theme.statusSuccess : Theme.inkPrimary)
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textTitle
                                font.weight: Font.DemiBold
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("最近动作: %1").arg(AppController.doorLastReason)
                                color: Theme.inkSecondary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textMeta
                                wrapMode: Text.WordWrap
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("门磁传感: %1").arg(AppController.doorOpen ? qsTr("门已打开 (超时10秒将告警)") : qsTr("门已闭合"))
                                color: AppController.doorOpen ? Theme.statusWarning : Theme.inkSecondary
                                font.pixelSize: Theme.textMeta
                                font.weight: Font.Medium
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    AppButton {
                        Layout.fillWidth: true
                        variant: "secondary"
                        text: qsTr("模拟管理员开锁 (3秒)")
                        onClicked: AppController.remoteTestUnlock()
                    }

                    AppButton {
                        Layout.fillWidth: true
                        variant: "secondary"
                        text: qsTr("触发室内出门按钮")
                        onClicked: AppController.triggerExitButton()
                    }

                    AppButton {
                        Layout.fillWidth: true
                        variant: "secondary"
                        active: AppController.doorOpen
                        text: AppController.doorOpen ? qsTr("模拟关门 (门磁闭合)") : qsTr("模拟推门不关 (测试门超时告警)")
                        onClicked: AppController.simulateDoorOpen(!AppController.doorOpen)
                    }

                    AppButton {
                        Layout.fillWidth: true
                        variant: "ghost"
                        enabled: AppController.doorUnlocked
                        text: qsTr("立即手动上锁")
                        onClicked: AppController.lockDoorNow()
                    }
                }
            }
        }
    }

    Item {
        anchors.fill: parent
        z: 920
        visible: root.confirmUnpairOpen
        Keys.onEscapePressed: root.confirmUnpairOpen = false

        Rectangle {
            anchors.fill: parent
            color: Theme.backdropInk

            MouseArea {
                anchors.fill: parent
                onClicked: root.confirmUnpairOpen = false
            }
        }

        Rectangle {
            width: Math.min(420, parent.width - 48)
            implicitHeight: modalCol.implicitHeight + 40
            anchors.centerIn: parent
            radius: Theme.radiusLg
            color: Theme.surface
            border.width: 1
            border.color: Theme.borderStrong

            MouseArea {
                anchors.fill: parent
                onPressed: function(mouse) { mouse.accepted = true }
            }

            ColumnLayout {
                id: modalCol
                anchors.fill: parent
                anchors.margins: 20
                spacing: Theme.spaceMd

                Label {
                    text: qsTr("确认解绑并重置设备？")
                    color: Theme.inkPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("此操作将清除当前与中心 Hub 的配对关系并重置本地同步游标（%1）。").arg(AppController.deviceCode)
                    color: Theme.inkSecondary
                    font.pixelSize: Theme.textTable
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    Item { Layout.fillWidth: true }

                    AppButton {
                        text: qsTr("取消")
                        compact: true
                        variant: "secondary"
                        onClicked: root.confirmUnpairOpen = false
                    }

                    AppButton {
                        text: qsTr("确认解绑")
                        compact: true
                        variant: "danger"
                        onClicked: {
                            root.confirmUnpairOpen = false
                            AppController.unpairAndReset()
                        }
                    }
                }
            }
        }
    }
}
