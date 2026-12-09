import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    RowLayout {
        anchors.fill: parent
        spacing: 20

        NeuPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusLg

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("已同步本门授权底库 (%1)").arg(AppController.personCount)
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    NeuButton {
                        text: qsTr("拉取同步")
                        enabled: AppController.paired
                        onClicked: AppController.syncNow()
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 10
                    model: AppController.personsList

                    delegate: NeuWell {
                        id: personDelegate
                        required property var modelData
                        width: ListView.view.width
                        height: 60
                        radius: Theme.radiusMd

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: Theme.spaceSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: personDelegate.modelData.name
                                    color: Theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    text: qsTr("学/工号: %1 · 类型/宿舍: %2 · 特征数: %3")
                                        .arg(personDelegate.modelData.employeeCode || "-")
                                        .arg(personDelegate.modelData.department || "-")
                                        .arg(personDelegate.modelData.embeddingCount)
                                    color: Theme.textSecondary
                                    font.pixelSize: 12
                                }
                            }

                            StatusBadge {
                                label: qsTr("云端下发")
                                tone: Theme.accent
                            }
                        }
                    }
                }
            }
        }

        NeuPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusLg

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("本地通行 Outbox 队列 (待传 %1)").arg(AppController.pendingOutboxCount)
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }

                    Item { Layout.fillWidth: true }

                    NeuButton {
                        text: qsTr("立即补传")
                        primary: AppController.paired && AppController.pendingOutboxCount > 0
                        enabled: AppController.paired && AppController.pendingOutboxCount > 0
                        onClicked: AppController.flushOutboxNow()
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 10
                    model: AppController.recentLogs

                    delegate: NeuWell {
                        id: logDelegate
                        required property var modelData
                        width: ListView.view.width
                        height: 62
                        radius: Theme.radiusMd

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: Theme.spaceSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: qsTr("%1 · %2").arg(logDelegate.modelData.personName).arg(logDelegate.modelData.eventType)
                                    color: Theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    text: qsTr("%1 · 活体: %2 · 相似度: %3")
                                        .arg(logDelegate.modelData.createdAt)
                                        .arg(Number(logDelegate.modelData.livenessScore).toFixed(2))
                                        .arg(Number(logDelegate.modelData.similarityScore).toFixed(2))
                                    color: Theme.textSecondary
                                    font.pixelSize: 12
                                }
                            }

                            StatusBadge {
                                label: logDelegate.modelData.syncState === 1 ? qsTr("已同步") : qsTr("待补传")
                                tone: logDelegate.modelData.syncState === 1 ? Theme.success : Theme.warning
                            }

                            StatusBadge {
                                label: logDelegate.modelData.livenessStatus
                                tone: logDelegate.modelData.livenessStatus === "REAL"
                                    ? Theme.success
                                    : Theme.danger
                            }
                        }
                    }
                }
            }
        }
    }
}
