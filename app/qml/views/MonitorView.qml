import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceMd

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceMd

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: 420
                radius: Theme.radiusLg
                color: Theme.bgSurface
                border.width: 1
                border.color: Theme.border

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.spaceMd

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("实时视觉采集与活体防伪视窗")
                            color: Theme.textPrimary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        StatusBadge {
                            label: AppController.cameraActive ? qsTr("采集中 (1080P)") : qsTr("待机中")
                            tone: AppController.cameraActive ? Theme.success : Theme.warning
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radiusMd
                        color: Theme.bgPrimary
                        border.width: 1
                        border.color: Theme.border

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: Theme.spaceSm

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: AppController.cameraActive
                                    ? qsTr("IMX219 + RKISP1 实时识别流水线运行中")
                                    : qsTr("摄像头未开启 — 点击下方按钮启动采集与分析")
                                color: Theme.textPrimary
                                font.pixelSize: 15
                                font.weight: Font.Medium
                            }

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("推理策略: 限核 A53 · %1 线程 · 限频 %2 FPS")
                                    .arg(AppController.cpuThreadLimit)
                                    .arg(AppController.inferenceFpsLimit)
                                color: Theme.textSecondary
                                font.pixelSize: 13
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        Button {
                            text: AppController.cameraActive ? qsTr("暂停采集") : qsTr("启动实时识别")
                            onClicked: AppController.toggleCamera()
                        }

                        Button {
                            text: qsTr("重载 ONNX 模型")
                            onClicked: AppController.reloadModels()
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("引擎: %1").arg(AppController.engineSummary)
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                spacing: Theme.spaceMd

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: summaryCol.implicitHeight + Theme.spaceLg
                    radius: Theme.radiusLg
                    color: Theme.bgSurface
                    border.width: 1
                    border.color: Theme.border

                    ColumnLayout {
                        id: summaryCol
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: Theme.spaceSm

                        Label {
                            text: qsTr("端侧运行概览")
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }

                        Label {
                            text: qsTr("核心温度: %1 (%2)")
                                .arg(AppController.boardTempText)
                                .arg(AppController.thermalStatus)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Label {
                            text: qsTr("人员底库: %1 人").arg(AppController.personCount)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Label {
                            text: qsTr("今日比对: %1 次").arg(AppController.todayAccessCount)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Label {
                            text: qsTr("拦截假体攻击: %1 次").arg(AppController.spoofBlockedCount)
                            color: AppController.spoofBlockedCount > 0 ? Theme.danger : Theme.textSecondary
                            font.pixelSize: 13
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusLg
                    color: Theme.bgSurface
                    border.width: 1
                    border.color: Theme.border

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: Theme.spaceSm

                        Label {
                            text: qsTr("模型与热控调节")
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }

                        Label {
                            text: qsTr("推理频率上限: %1 FPS").arg(AppController.inferenceFpsLimit)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Slider {
                            Layout.fillWidth: true
                            from: 1
                            to: 30
                            stepSize: 1
                            value: AppController.inferenceFpsLimit
                            onMoved: AppController.inferenceFpsLimit = Math.round(value)
                        }

                        Label {
                            text: qsTr("OpenCV 线程上限: %1").arg(AppController.cpuThreadLimit)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }

                        Slider {
                            Layout.fillWidth: true
                            from: 1
                            to: 6
                            stepSize: 1
                            value: AppController.cpuThreadLimit
                            onMoved: AppController.cpuThreadLimit = Math.round(value)
                        }

                        Item {
                            Layout.fillHeight: true
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Web 后台地址: %1").arg(AppController.webDashboardUrl)
                            color: Theme.accent
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }
        }
    }
}
