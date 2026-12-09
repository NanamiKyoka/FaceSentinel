pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    readonly property color liveBoxColor: {
        if (!AppController.faceDetected) {
            return "#64748B"
        }
        if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
            return "#EF4444"
        }
        if (AppController.liveLivenessStatus === "QUALITY_WARN"
                || AppController.liveLivenessStatus === "UNCERTAIN"
                || AppController.liveLivenessStatus === "MULTI_FACE"
                || AppController.liveEventType === "LATE_RETURN"
                || AppController.liveEventType === "EXPIRED"
                || AppController.liveEventType === "OUT_OF_SCHEDULE") {
            return "#F59E0B"
        }
        if (AppController.liveMatchedName.length > 0) {
            return "#22C55E"
        }
        return "#6366F1"
    }

    Connections {
        target: AppController
        function onFrameAvailable(frame) {
            if (root.visible) {
                preview.setFrame(frame)
            }
        }
        function onCameraStateChanged() {
            if (!AppController.cameraActive) {
                preview.clear()
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#090D16"
        clip: true

        CameraPreviewItem {
            id: preview
            anchors.fill: parent
            fillCrop: true
        }

        Rectangle {
            visible: AppController.cameraActive && preview.hasFrame
            readonly property real guideH: Math.min(root.height * 0.48, root.width * 0.85)
            readonly property real guideW: guideH * 0.78
            x: Math.round((root.width - guideW) * 0.5)
            y: Math.round((root.height - guideH) * 0.44)
            width: Math.round(guideW)
            height: Math.round(guideH)
            color: "transparent"
            border.width: 2
            border.color: "#80818CF8"
            radius: 12
        }

        Repeater {
            model: (AppController.cameraActive && preview.hasFrame && AppController.faceDetected)
                ? AppController.faceBoxes
                : []

            delegate: Rectangle {
                id: boxDel
                required property int index
                required property var modelData
                readonly property bool isPrimary: index === 0
                x: Math.round(preview.paintedRect.x + Number(modelData.x) * preview.paintedRect.width)
                y: Math.round(preview.paintedRect.y + Number(modelData.y) * preview.paintedRect.height)
                width: Math.round(Number(modelData.w) * preview.paintedRect.width)
                height: Math.round(Number(modelData.h) * preview.paintedRect.height)
                color: "transparent"
                border.width: isPrimary ? 2 : 1
                border.color: root.liveBoxColor
                radius: 6

                Rectangle {
                    visible: boxDel.isPrimary
                    x: 0
                    y: parent.y > 32 ? -30 : 4
                    width: Math.min(root.width - 16, boxLabel.implicitWidth + 16)
                    height: 26
                    radius: 4
                    color: root.liveBoxColor

                    Label {
                        id: boxLabel
                        anchors.centerIn: parent
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        color: "#FFFFFF"
                        text: {
                            if (AppController.liveLivenessStatus === "MULTI_FACE") {
                                return qsTr("多人 (%1)").arg(AppController.faceCount)
                            }
                            if (AppController.liveLivenessStatus === "PAPER_SPOOF") {
                                return qsTr("纸质假体")
                            }
                            if (AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                                return qsTr("屏幕翻拍")
                            }
                            if (AppController.liveMatchedName.length > 0) {
                                return AppController.liveMatchedName
                            }
                            if (AppController.liveLivenessStatus === "QUALITY_WARN") {
                                return AppController.liveLivenessText
                            }
                            return AppController.liveLivenessStatus === "REAL" ? qsTr("真人·未授权") : qsTr("核验中")
                        }
                    }
                }
            }
        }

        ColumnLayout {
            anchors.centerIn: parent
            visible: !preview.hasFrame
            width: parent.width - 32
            spacing: 8

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: AppController.cameraActive ? AppController.cameraStatusText : qsTr("摄像头已停止（请在 Web 端控制）")
                color: "#E2E8F0"
                font.pixelSize: 15
                font.weight: Font.Bold
            }
        }

        Rectangle {
            id: topHud
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 6
            height: 36
            radius: 6
            color: "#000000"
            border.width: 1
            border.color: "#475569"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 8
                spacing: 6

                Rectangle {
                    Layout.preferredWidth: 10
                    Layout.preferredHeight: 10
                    radius: 5
                    color: AppController.cameraActive
                        ? (AppController.hubOnline ? "#22C55E" : "#38BDF8")
                        : "#F59E0B"
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.paired
                        ? AppController.deviceCode
                        : qsTr("底库 %1 人").arg(AppController.personCount)
                    color: "#FFFFFF"
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Rectangle {
                    implicitWidth: dirText.implicitWidth + 12
                    implicitHeight: 24
                    radius: 4
                    color: AppController.activeDirection === "OUT" ? "#92400E" : "#4338CA"

                    Label {
                        id: dirText
                        anchors.centerIn: parent
                        text: AppController.activeDirection === "OUT" ? qsTr("出门") : qsTr("进门")
                        color: "#FFFFFF"
                        font.pixelSize: 13
                        font.weight: Font.Bold
                    }
                }

                Rectangle {
                    implicitWidth: lockText.implicitWidth + 12
                    implicitHeight: 24
                    radius: 4
                    color: AppController.doorUnlocked ? "#15803D" : "#1E293B"
                    border.width: 1
                    border.color: AppController.doorUnlocked ? "#22C55E" : "#64748B"

                    Label {
                        id: lockText
                        anchors.centerIn: parent
                        text: AppController.doorUnlocked ? qsTr("已开锁") : qsTr("已上锁")
                        color: "#FFFFFF"
                        font.pixelSize: 13
                        font.weight: Font.Bold
                    }
                }
            }
        }

        Rectangle {
            visible: !AppController.paired && AppController.pairingCode.length > 0
            anchors.top: topHud.bottom
            anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            width: pairHudLabel.implicitWidth + 20
            height: 28
            radius: 6
            color: "#000000"
            border.width: 1
            border.color: "#F59E0B"

            Label {
                id: pairHudLabel
                anchors.centerIn: parent
                text: qsTr("配对码: %1").arg(AppController.pairingCode)
                color: "#FBBF24"
                font.pixelSize: 14
                font.weight: Font.Bold
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 6
            height: bottomCol.implicitHeight + 16
            radius: 6
            color: "#000000"
            border.width: 1
            border.color: "#475569"

            ColumnLayout {
                id: bottomCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4

                Label {
                    Layout.fillWidth: true
                    text: AppController.cameraActive ? AppController.liveLivenessText : qsTr("摄像头已暂停")
                    color: {
                        if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                            return "#F87171"
                        }
                        if (AppController.liveMatchedName.length > 0 && AppController.doorUnlocked) {
                            return "#4ADE80"
                        }
                        return "#FFFFFF"
                    }
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: {
                        const simStr = AppController.liveSimilarity > 0 ? Number(AppController.liveSimilarity).toFixed(2) : "--"
                        const msStr = AppController.inferenceMode === "STANDBY"
                            ? qsTr("待机")
                            : (AppController.latestInferenceMs > 0 ? qsTr("%1ms").arg(Number(AppController.latestInferenceMs).toFixed(0)) : "--")
                        return qsTr("相似 %1 · %2 · %3").arg(simStr).arg(msStr).arg(AppController.boardTempText)
                    }
                    color: "#E2E8F0"
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
            }
        }
    }
}
