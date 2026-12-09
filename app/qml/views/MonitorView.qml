pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    readonly property color liveBoxColor: {
        if (!AppController.faceDetected) {
            return Theme.border
        }
        if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
            return Theme.danger
        }
        if (AppController.liveLivenessStatus === "QUALITY_WARN"
                || AppController.liveLivenessStatus === "UNCERTAIN"
                || AppController.liveLivenessStatus === "MULTI_FACE"
                || AppController.liveEventType === "LATE_RETURN"
                || AppController.liveEventType === "EXPIRED"
                || AppController.liveEventType === "OUT_OF_SCHEDULE") {
            return Theme.warning
        }
        if (AppController.liveMatchedName.length > 0) {
            return Theme.success
        }
        return Theme.accent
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

    RowLayout {
        anchors.fill: parent
        spacing: 20

        NeuPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 520
            Layout.preferredWidth: 720
            radius: Theme.radiusLg

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceMd

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    Label {
                        text: qsTr("实时视觉采集与门禁放行视窗")
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    StatusBadge {
                        label: AppController.activeDirection === "OUT" ? qsTr("出门通道 (OUT)") : qsTr("进门通道 (IN)")
                        tone: AppController.activeDirection === "OUT" ? Theme.warning : Theme.accent
                    }

                    NeuButton {
                        visible: AppController.canSwitchDirection
                        text: AppController.activeDirection === "OUT" ? qsTr("切为进门") : qsTr("切为出门")
                        onClicked: AppController.activeDirection = (AppController.activeDirection === "OUT" ? "IN" : "OUT")
                    }

                    StatusBadge {
                        label: AppController.doorStatusText
                        tone: AppController.doorAlarmActive
                            ? Theme.danger
                            : (AppController.doorUnlocked ? Theme.success : Theme.textSecondary)
                    }

                    Label {
                        visible: AppController.cameraActive && (AppController.latestInferenceMs > 0 || AppController.inferenceMode === "STANDBY")
                        text: {
                            if (AppController.inferenceMode === "STANDBY") {
                                return qsTr("待机休眠")
                            }
                            if (AppController.inferenceMode === "COOLDOWN_HOLD") {
                                return qsTr("轻量追踪: %1 ms").arg(Number(AppController.latestInferenceMs).toFixed(1))
                            }
                            return qsTr("推理: %1 ms").arg(Number(AppController.latestInferenceMs).toFixed(1))
                        }
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    StatusBadge {
                        label: AppController.cameraActive ? AppController.cameraStatusText : qsTr("待机中")
                        tone: AppController.cameraActive ? Theme.accent : Theme.warning
                    }
                }

                NeuWell {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusMd
                    darkWell: AppController.cameraActive && preview.hasFrame
                    clipContent: true

                    CameraPreviewItem {
                        id: preview
                        anchors.fill: parent
                    }

                    Rectangle {
                        visible: AppController.cameraActive && preview.hasFrame
                        readonly property real guideH: preview.paintedRect.height * 0.50
                        readonly property real guideW: guideH * 0.78
                        x: preview.paintedRect.x + (preview.paintedRect.width - guideW) * 0.5
                        y: preview.paintedRect.y + (preview.paintedRect.height - guideH) * 0.44
                        width: guideW
                        height: guideH
                        color: "transparent"
                        border.width: 1.5
                        border.color: "#804F46E5"
                        radius: 14
                    }

                    Repeater {
                        model: (AppController.cameraActive && preview.hasFrame && AppController.faceDetected)
                            ? AppController.faceBoxes
                            : []

                        delegate: Rectangle {
                            id: faceBoxDelegate
                            required property int index
                            required property var modelData
                            readonly property bool isPrimary: index === 0
                            x: preview.paintedRect.x + Number(modelData.x) * preview.paintedRect.width
                            y: preview.paintedRect.y + Number(modelData.y) * preview.paintedRect.height
                            width: Number(modelData.w) * preview.paintedRect.width
                            height: Number(modelData.h) * preview.paintedRect.height
                            color: "transparent"
                            border.width: isPrimary ? 2 : 1.5
                            border.color: root.liveBoxColor
                            radius: 8

                            Rectangle {
                                visible: faceBoxDelegate.isPrimary || AppController.liveLivenessStatus === "MULTI_FACE"
                                anchors.left: parent.left
                                anchors.bottom: parent.top
                                anchors.bottomMargin: 6
                                width: overlayLabel.implicitWidth + 18
                                height: overlayLabel.implicitHeight + 10
                                radius: 8
                                color: root.liveBoxColor

                                Label {
                                    id: overlayLabel
                                    anchors.centerIn: parent
                                    text: {
                                        if (!faceBoxDelegate.isPrimary) {
                                            return qsTr("同框人员 #%1").arg(faceBoxDelegate.index + 1)
                                        }
                                        if (AppController.liveLivenessStatus === "MULTI_FACE") {
                                            return qsTr("多人同框 (%1人) · 请单人通行").arg(AppController.faceCount)
                                        }
                                        if (AppController.liveLivenessStatus === "PAPER_SPOOF") {
                                            return qsTr("假体拦截 · 纸质照片 (%1)").arg(Number(AppController.liveLivenessScore).toFixed(2))
                                        }
                                        if (AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                                            return qsTr("假体拦截 · 屏幕翻拍 (%1)").arg(Number(AppController.liveLivenessScore).toFixed(2))
                                        }
                                        if (AppController.liveLivenessStatus === "QUALITY_WARN") {
                                            return AppController.liveLivenessText
                                        }
                                        if (AppController.liveLivenessStatus === "UNCERTAIN") {
                                            return qsTr("活体核验中 (%1)").arg(Number(AppController.liveLivenessScore).toFixed(2))
                                        }
                                        if (AppController.liveMatchedName.length > 0) {
                                            if (AppController.liveEventType === "LATE_RETURN") {
                                                return qsTr("%1 · 晚归放行 · 相似 %2")
                                                    .arg(AppController.liveMatchedName)
                                                    .arg(Number(AppController.liveSimilarity).toFixed(2))
                                            }
                                            return qsTr("%1 · 活体 %2 · 相似 %3")
                                                .arg(AppController.liveMatchedName)
                                                .arg(Number(AppController.liveLivenessScore).toFixed(2))
                                                .arg(Number(AppController.liveSimilarity).toFixed(2))
                                        }
                                        return qsTr("活体真人 %1 · 未授权")
                                            .arg(Number(AppController.liveLivenessScore).toFixed(2))
                                    }
                                    color: "#ffffff"
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        visible: !preview.hasFrame
                        spacing: Theme.spaceSm

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: AppController.cameraActive
                                ? AppController.cameraStatusText
                                : qsTr("摄像头未开启 — 点击下方按钮启动采集与分析")
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("推理策略: 本地闭环识别 · %1 线程 · 限频 %2 FPS")
                                .arg(AppController.cpuThreadLimit)
                                .arg(AppController.inferenceFpsLimit)
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    NeuButton {
                        text: AppController.cameraActive ? qsTr("暂停采集") : qsTr("启动实时识别")
                        primary: !AppController.cameraActive
                        active: AppController.cameraActive
                        onClicked: AppController.toggleCamera()
                    }

                    NeuButton {
                        text: qsTr("重载 ONNX 模型")
                        onClicked: AppController.reloadModels()
                    }

                    StatusBadge {
                        visible: AppController.cameraActive
                        label: AppController.liveLivenessText
                        tone: root.liveBoxColor
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Label {
                        text: AppController.engineSummary
                        color: Theme.textSecondary
                        font.pixelSize: 12
                    }
                }
            }
        }

        ColumnLayout {
            Layout.preferredWidth: 300
            Layout.minimumWidth: 300
            Layout.maximumWidth: 300
            Layout.fillWidth: false
            Layout.fillHeight: true
            spacing: 20

            NeuPanel {
                Layout.fillWidth: true
                implicitHeight: summaryCol.implicitHeight + Theme.spaceLg + 8
                radius: Theme.radiusLg

                ColumnLayout {
                    id: summaryCol
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("端侧运行概览")
                            color: Theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: AppController.deviceCode
                            color: Theme.accent
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 10
                        rowSpacing: 10

                        NeuWell {
                            Layout.fillWidth: true
                            implicitHeight: 62
                            radius: Theme.radiusSm

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 2

                                Label {
                                    text: qsTr("核心温度")
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: AppController.boardTempText
                                    color: Theme.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        NeuWell {
                            Layout.fillWidth: true
                            implicitHeight: 62
                            radius: Theme.radiusSm

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 2

                                Label {
                                    text: qsTr("本门授权")
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: qsTr("%1 人").arg(AppController.personCount)
                                    color: Theme.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        NeuWell {
                            Layout.fillWidth: true
                            implicitHeight: 62
                            radius: Theme.radiusSm

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 2

                                Label {
                                    text: qsTr("今日比对")
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: qsTr("%1 次").arg(AppController.todayAccessCount)
                                    color: Theme.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        NeuWell {
                            Layout.fillWidth: true
                            implicitHeight: 62
                            radius: Theme.radiusSm

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 2

                                Label {
                                    text: qsTr("拦截假体")
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: qsTr("%1 次").arg(AppController.spoofBlockedCount)
                                    color: AppController.spoofBlockedCount > 0 ? Theme.danger : Theme.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                }
                            }
                        }
                    }

                    Label {
                        text: qsTr("热控: %1 · seq=%2 · 待传 %3 条")
                            .arg(AppController.thermalStatus)
                            .arg(AppController.lastSyncSeq)
                            .arg(AppController.pendingOutboxCount)
                        color: AppController.pendingOutboxCount > 0 ? Theme.warning : Theme.textSecondary
                        font.pixelSize: 12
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
                    spacing: 10

                    Label {
                        text: qsTr("模型与热控调节")
                        color: Theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("推理频率上限")
                            color: Theme.textBody
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: qsTr("%1 FPS").arg(AppController.inferenceFpsLimit)
                            color: Theme.accent
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }

                    NeuSlider {
                        Layout.fillWidth: true
                        from: 1
                        to: 30
                        stepSize: 1
                        value: AppController.inferenceFpsLimit
                        onMoved: AppController.inferenceFpsLimit = Math.round(value)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("OpenCV 线程上限")
                            color: Theme.textBody
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: qsTr("%1 线程").arg(AppController.cpuThreadLimit)
                            color: Theme.accent
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }

                    NeuSlider {
                        Layout.fillWidth: true
                        from: 1
                        to: 6
                        stepSize: 1
                        value: AppController.cpuThreadLimit
                        onMoved: AppController.cpuThreadLimit = Math.round(value)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("智能熄屏停止识别")
                            color: Theme.textBody
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        NeuButton {
                            implicitHeight: 28
                            implicitWidth: 68
                            active: AppController.smartSleepEnabled
                            text: AppController.smartSleepEnabled ? qsTr("%1 秒").arg(AppController.screenOffDelaySec) : qsTr("关闭")
                            onClicked: AppController.smartSleepEnabled = !AppController.smartSleepEnabled
                        }
                    }

                    NeuSlider {
                        Layout.fillWidth: true
                        enabled: AppController.smartSleepEnabled
                        from: 5
                        to: 120
                        stepSize: 5
                        value: AppController.screenOffDelaySec
                        onMoved: AppController.screenOffDelaySec = Math.round(value)
                    }

                    Item {
                        Layout.fillHeight: true
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("本地诊断: %1/api/health").arg(AppController.webDashboardUrl)
                        color: Theme.textMuted
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }
                }
            }
        }
    }
}
