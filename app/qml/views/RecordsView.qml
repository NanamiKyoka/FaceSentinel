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
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("人脸底库列表 (%1)").arg(AppController.personCount)
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Button {
                        text: qsTr("刷新")
                        onClicked: AppController.refreshDashboard()
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: AppController.personsList

                    delegate: Rectangle {
                        id: personDelegate
                        required property var modelData
                        width: ListView.view.width
                        height: 54
                        radius: Theme.radiusMd
                        color: Theme.bgElevated
                        border.width: 1
                        border.color: Theme.border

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
                                    font.weight: Font.Medium
                                }

                                Label {
                                    text: qsTr("编号: %1 · 部门: %2 · 特征数: %3")
                                        .arg(personDelegate.modelData.employeeCode || "-")
                                        .arg(personDelegate.modelData.department || "-")
                                        .arg(personDelegate.modelData.embeddingCount)
                                    color: Theme.textSecondary
                                    font.pixelSize: 12
                                }
                            }

                            Button {
                                text: qsTr("删除")
                                onClicked: AppController.removePerson(personDelegate.modelData.id)
                            }
                        }
                    }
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
                    text: qsTr("最近识别与防伪日志")
                    color: Theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: AppController.recentLogs

                    delegate: Rectangle {
                        id: logDelegate
                        required property var modelData
                        width: ListView.view.width
                        height: 54
                        radius: Theme.radiusMd
                        color: Theme.bgElevated
                        border.width: 1
                        border.color: Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: Theme.spaceSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: logDelegate.modelData.personName
                                    color: Theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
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
