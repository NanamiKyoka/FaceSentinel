import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property string feedbackMessage: ""

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusLg
        color: Theme.bgSurface
        border.width: 1
        border.color: Theme.border

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spaceLg
            spacing: Theme.spaceMd

            Label {
                text: qsTr("人员建档与人脸入库")
                color: Theme.textPrimary
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }

            Label {
                text: qsTr("登记基础身份信息后，后续步骤将绑定活体抓拍并写入 128 维 SFace 特征库。")
                color: Theme.textSecondary
                font.pixelSize: 13
            }

            GridLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 540
                columns: 2
                rowSpacing: Theme.spaceMd
                columnSpacing: Theme.spaceMd

                Label {
                    text: qsTr("姓名")
                    color: Theme.textSecondary
                }

                TextField {
                    id: nameInput
                    Layout.fillWidth: true
                    placeholderText: qsTr("请输入姓名")
                }

                Label {
                    text: qsTr("工号 / 编号")
                    color: Theme.textSecondary
                }

                TextField {
                    id: codeInput
                    Layout.fillWidth: true
                    placeholderText: qsTr("例如 EMP-001")
                }

                Label {
                    text: qsTr("部门 / 分组")
                    color: Theme.textSecondary
                }

                TextField {
                    id: deptInput
                    Layout.fillWidth: true
                    placeholderText: qsTr("例如 研发部")
                }
            }

            RowLayout {
                spacing: Theme.spaceMd

                Button {
                    text: qsTr("保存建档信息")
                    enabled: nameInput.text.trim().length > 0
                    onClicked: {
                        const ok = AppController.enrollPerson(
                            nameInput.text,
                            codeInput.text,
                            deptInput.text
                        )
                        if (ok) {
                            root.feedbackMessage = qsTr("已建档: %1").arg(nameInput.text.trim())
                            nameInput.text = ""
                            codeInput.text = ""
                            deptInput.text = ""
                        } else {
                            root.feedbackMessage = qsTr("建档失败，请检查数据库状态")
                        }
                    }
                }

                Label {
                    text: root.feedbackMessage
                    color: Theme.accent
                    font.pixelSize: 13
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
