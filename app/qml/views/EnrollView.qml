import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    Connections {
        target: AppController
        function onFrameAvailable(frame) {
            enrollPreview.setFrame(frame)
        }
        function onCameraStateChanged() {
            if (!AppController.cameraActive) {
                enrollPreview.clear()
            }
        }
    }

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

                Label {
                    text: qsTr("人员建档与活体采脸入库")
                    color: Theme.textPrimary
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }

                Label {
                    text: qsTr("请先开启摄像头正对镜头，系统将通过活体检测后自动提取 128 维 SFace 特征写入底库。")
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                GridLayout {
                    Layout.fillWidth: true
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
                    spacing: Theme.spaceSm

                    Button {
                        text: qsTr("活体采脸并入库")
                        enabled: nameInput.text.trim().length > 0 && AppController.cameraActive
                        onClicked: {
                            const ok = AppController.enrollPersonWithFace(
                                nameInput.text,
                                codeInput.text,
                                deptInput.text
                            )
                            if (ok) {
                                nameInput.text = ""
                                codeInput.text = ""
                                deptInput.text = ""
                            }
                        }
                    }

                    Button {
                        text: qsTr("仅保存档案")
                        enabled: nameInput.text.trim().length > 0
                        onClicked: {
                            const ok = AppController.enrollPerson(
                                nameInput.text,
                                codeInput.text,
                                deptInput.text
                            )
                            if (ok) {
                                nameInput.text = ""
                                codeInput.text = ""
                                deptInput.text = ""
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.lastEnrollMessage
                    color: Theme.accent
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }

                Item {
                    Layout.fillHeight: true
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 400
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
                        text: qsTr("采脸预览")
                        color: Theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Button {
                        text: AppController.cameraActive ? qsTr("关闭相机") : qsTr("打开相机")
                        onClicked: AppController.toggleCamera()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusMd
                    color: Theme.bgPrimary
                    border.width: 1
                    border.color: Theme.border
                    clip: true

                    CameraPreviewItem {
                        id: enrollPreview
                        anchors.fill: parent
                    }

                    Rectangle {
                        visible: AppController.cameraActive && enrollPreview.hasFrame && AppController.faceDetected
                        x: enrollPreview.paintedRect.x + AppController.faceNormX * enrollPreview.paintedRect.width
                        y: enrollPreview.paintedRect.y + AppController.faceNormY * enrollPreview.paintedRect.height
                        width: AppController.faceNormW * enrollPreview.paintedRect.width
                        height: AppController.faceNormH * enrollPreview.paintedRect.height
                        color: "transparent"
                        border.width: 2
                        border.color: {
                            if (AppController.liveLivenessStatus === "REAL") {
                                return Theme.success
                            }
                            if (AppController.liveLivenessStatus === "PAPER_SPOOF"
                                    || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                                return Theme.danger
                            }
                            return Theme.warning
                        }
                        radius: 6
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: !enrollPreview.hasFrame
                        text: qsTr("请先开启摄像头以预览人脸")
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.cameraActive ? AppController.liveLivenessText : qsTr("摄像头未启动")
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }
            }
        }
    }
}
