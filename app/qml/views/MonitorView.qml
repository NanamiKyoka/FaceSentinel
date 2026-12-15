pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    readonly property string liveToneVariant: {
        if (!AppController.faceDetected) {
            return "neutral"
        }
        if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
            return "danger"
        }
        if (AppController.liveLivenessStatus === "QUALITY_WARN"
                || AppController.liveLivenessStatus === "UNCERTAIN"
                || AppController.liveLivenessStatus === "MULTI_FACE"
                || AppController.liveEventType === "LATE_RETURN"
                || AppController.liveEventType === "EXPIRED"
                || AppController.liveEventType === "OUT_OF_SCHEDULE") {
            return "warning"
        }
        if (AppController.liveMatchedName.length > 0) {
            return "success"
        }
        return "accent"
    }

    readonly property color liveBoxColor: {
        switch (liveToneVariant) {
        case "danger": return Theme.statusDanger
        case "warning": return Theme.statusWarning
        case "success": return Theme.statusSuccess
        case "accent": return Theme.accentPrimary
        default: return Theme.borderStrong
        }
    }

    onVisibleChanged: {
        if (visible && preview.width > 0 && preview.height > 0) {
            AppController.setPreviewViewport(Math.round(preview.width), Math.round(preview.height), preview.fillCrop)
        }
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

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceMd

        MetricStrip {
            Layout.fillWidth: true
            items: [
                {
                    label: qsTr("核心温度"),
                    value: AppController.boardTempText,
                    meta: qsTr("热控状态: %1").arg(AppController.thermalStatus),
                    tone: "default"
                },
                {
                    label: qsTr("本门授权底库"),
                    value: qsTr("%1 人").arg(AppController.personCount),
                    meta: qsTr("SYNC SEQ %1").arg(AppController.lastSyncSeq),
                    tone: "accent"
                },
                {
                    label: qsTr("今日比对核验"),
                    value: qsTr("%1 次").arg(AppController.todayAccessCount),
                    meta: AppController.activeDirection === "OUT" ? qsTr("当前通道: OUT") : qsTr("当前通道: IN"),
                    tone: "default"
                },
                {
                    label: qsTr("假体拦截 / 待传"),
                    value: qsTr("%1 / %2").arg(AppController.spoofBlockedCount).arg(AppController.pendingOutboxCount),
                    meta: AppController.pendingOutboxCount > 0 ? qsTr("队列待补传") : qsTr("队列已清空"),
                    tone: AppController.spoofBlockedCount > 0 ? "danger" : (AppController.pendingOutboxCount > 0 ? "warning" : "success")
                }
            ]
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spaceMd

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 500
                radius: Theme.radiusLg
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        Label {
                            text: qsTr("实时视觉采集与门禁放行视窗")
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.textSection
                            font.weight: Font.DemiBold
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        StatusBadge {
                            label: AppController.activeDirection === "OUT" ? qsTr("出门 OUT") : qsTr("进门 IN")
                            variant: AppController.activeDirection === "OUT" ? "warning" : "accent"
                            monospace: true
                        }

                        AppButton {
                            visible: AppController.canSwitchDirection
                            compact: true
                            text: AppController.activeDirection === "OUT" ? qsTr("切为进门") : qsTr("切为出门")
                            onClicked: AppController.activeDirection = (AppController.activeDirection === "OUT" ? "IN" : "OUT")
                        }

                        Label {
                            visible: AppController.cameraActive && (AppController.latestInferenceMs > 0 || AppController.inferenceMode === "STANDBY")
                            text: {
                                if (AppController.inferenceMode === "STANDBY") {
                                    return qsTr("STANDBY")
                                }
                                if (AppController.inferenceMode === "COOLDOWN_HOLD") {
                                    return qsTr("TRACK %1 ms").arg(Number(AppController.latestInferenceMs).toFixed(1))
                                }
                                return qsTr("INFER %1 ms").arg(Number(AppController.latestInferenceMs).toFixed(1))
                            }
                            color: Theme.inkSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                        }

                        StatusBadge {
                            label: AppController.cameraActive ? AppController.cameraStatusText : qsTr("待机中")
                            variant: AppController.cameraActive ? "success" : "warning"
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radiusMd
                        color: (AppController.cameraActive && preview.hasFrame) ? Theme.cameraWell : Theme.surfaceSubtle
                        border.width: 1
                        border.color: Theme.borderSubtle
                        clip: true

                        CameraPreviewItem {
                            id: preview
                            anchors.fill: parent
                            onWidthChanged: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
                            onHeightChanged: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
                            Component.onCompleted: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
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
                            border.width: 1
                            border.color: Qt.rgba(Theme.accentPrimary.r, Theme.accentPrimary.g, Theme.accentPrimary.b, 0.55)
                            radius: Theme.radiusLg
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
                                border.width: isPrimary ? 2 : 1
                                border.color: root.liveBoxColor
                                radius: Theme.radiusSm

                                Rectangle {
                                    visible: faceBoxDelegate.isPrimary || AppController.liveLivenessStatus === "MULTI_FACE"
                                    anchors.left: parent.left
                                    anchors.bottom: parent.top
                                    anchors.bottomMargin: 4
                                    width: overlayLabel.implicitWidth + 16
                                    height: overlayLabel.implicitHeight + 8
                                    radius: Theme.radiusSm
                                    color: root.liveBoxColor

                                    Label {
                                        id: overlayLabel
                                        anchors.centerIn: parent
                                        text: {
                                            if (!faceBoxDelegate.isPrimary) {
                                                return qsTr("同框 #%1").arg(faceBoxDelegate.index + 1)
                                            }
                                            if (AppController.liveLivenessStatus === "MULTI_FACE") {
                                                return qsTr("多人同框 (%1) · 请单人通行").arg(AppController.faceCount)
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
                                                    return qsTr("%1 · 晚归放行 · %2")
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
                                        color: "#FFFFFF"
                                        font.family: Theme.fontMono
                                        font.pixelSize: Theme.textMeta
                                        font.weight: Font.Medium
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
                                    : qsTr("摄像头未开启 — 点击下方主按钮启动采集与分析")
                                color: Theme.inkPrimary
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textSection
                                font.weight: Font.DemiBold
                            }

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("本地闭环识别 · %1 THREADS · LIMIT %2 FPS")
                                    .arg(AppController.cpuThreadLimit)
                                    .arg(AppController.inferenceFpsLimit)
                                color: Theme.inkSecondary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textMeta
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        AppButton {
                            text: AppController.cameraActive ? qsTr("暂停采集") : qsTr("启动实时识别")
                            variant: AppController.cameraActive ? "secondary" : "primary"
                            onClicked: AppController.toggleCamera()
                        }

                        AppButton {
                            text: qsTr("重载 ONNX 模型")
                            variant: "secondary"
                            onClicked: AppController.reloadModels()
                        }

                        StatusBadge {
                            visible: AppController.cameraActive
                            label: AppController.liveLivenessText
                            variant: root.liveToneVariant
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        Label {
                            text: AppController.engineSummary
                            color: Theme.inkSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.preferredWidth: 320
                Layout.minimumWidth: 320
                Layout.maximumWidth: 320
                Layout.fillWidth: false
                Layout.fillHeight: true
                spacing: Theme.spaceMd

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: liveCardCol.implicitHeight + 32
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.width: 1
                    border.color: Theme.borderSubtle

                    ColumnLayout {
                        id: liveCardCol
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                text: qsTr("实时核验反馈")
                                color: Theme.inkPrimary
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textSection
                                font.weight: Font.DemiBold
                            }

                            Item { Layout.fillWidth: true }

                            StatusBadge {
                                label: AppController.doorUnlocked ? qsTr("门锁已开") : qsTr("门锁闭合")
                                variant: AppController.doorAlarmActive
                                    ? "danger"
                                    : (AppController.doorUnlocked ? "success" : "neutral")
                            }
                        }

                        HairlineDivider {}

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: matchRow.implicitHeight + 20
                            radius: Theme.radiusMd
                            color: Theme.surfaceSubtle
                            border.width: 1
                            border.color: Theme.borderSubtle

                            ColumnLayout {
                                id: matchRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                Label {
                                    Layout.fillWidth: true
                                    text: AppController.liveMatchedName.length > 0
                                        ? AppController.liveMatchedName
                                        : (AppController.cameraActive ? qsTr("等待识别对象") : qsTr("采集已暂停"))
                                    color: Theme.inkPrimary
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.textTitle
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                StatusBadge {
                                    label: AppController.liveLivenessText
                                    variant: root.liveToneVariant
                                }
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: Theme.spaceSm
                            rowSpacing: 6

                            Label { text: qsTr("活体置信度"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: AppController.liveLivenessScore > 0 ? Number(AppController.liveLivenessScore).toFixed(3) : "--"
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                font.weight: Font.Medium
                            }

                            Label { text: qsTr("特征相似度"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: AppController.liveSimilarity > 0 ? Number(AppController.liveSimilarity).toFixed(3) : "--"
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                font.weight: Font.Medium
                            }

                            Label { text: qsTr("设备编号"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: AppController.deviceCode
                                color: Theme.accentPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceSm

                            AppButton {
                                Layout.fillWidth: true
                                compact: true
                                text: AppController.doorUnlocked ? qsTr("立即上锁") : qsTr("测试开门 (3s)")
                                variant: "secondary"
                                onClicked: AppController.doorUnlocked ? AppController.lockDoorNow() : AppController.remoteTestUnlock()
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.width: 1
                    border.color: Theme.borderSubtle

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: 8

                        Label {
                            text: qsTr("模型与热控调节")
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.textSection
                            font.weight: Font.DemiBold
                        }

                        HairlineDivider {}

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("推理频率上限")
                                color: Theme.inkSecondary
                                font.pixelSize: Theme.textTable
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: qsTr("%1 FPS").arg(AppController.inferenceFpsLimit)
                                color: Theme.accentPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                font.weight: Font.DemiBold
                            }
                        }

                        AppSlider {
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
                                color: Theme.inkSecondary
                                font.pixelSize: Theme.textTable
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: qsTr("%1 线程").arg(AppController.cpuThreadLimit)
                                color: Theme.accentPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                font.weight: Font.DemiBold
                            }
                        }

                        AppSlider {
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
                                color: Theme.inkSecondary
                                font.pixelSize: Theme.textTable
                            }
                            Item { Layout.fillWidth: true }
                            AppButton {
                                compact: true
                                monospace: true
                                implicitWidth: 74
                                active: AppController.smartSleepEnabled
                                text: AppController.smartSleepEnabled ? qsTr("%1 s").arg(AppController.screenOffDelaySec) : qsTr("关闭")
                                onClicked: AppController.smartSleepEnabled = !AppController.smartSleepEnabled
                            }
                        }

                        AppSlider {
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
                            text: qsTr("DIAG %1/api/health").arg(AppController.webDashboardUrl)
                            color: Theme.inkMuted
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }
        }
    }
}
