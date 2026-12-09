pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property bool showSettingsPopup: false
    readonly property bool isPortrait: width <= height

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

    GridLayout {
        anchors.fill: parent
        anchors.margins: 8
        columns: root.isPortrait ? 1 : 2
        columnSpacing: 8
        rowSpacing: 8

        NeuPanel {
            Layout.columnSpan: root.isPortrait ? 1 : 2
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            radius: Theme.radiusSm

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 8
                spacing: 6

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    color: AppController.cameraActive
                        ? (AppController.hubOnline ? Theme.success : Theme.accent)
                        : Theme.warning
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.paired
                        ? AppController.deviceCode
                        : qsTr("门禁闸机 · 底库 %1").arg(AppController.personCount)
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Rectangle {
                    implicitWidth: dirLabel.implicitWidth + 14
                    implicitHeight: 24
                    radius: 12
                    color: AppController.activeDirection === "OUT"
                        ? Qt.rgba(0.706, 0.325, 0.035, 0.14)
                        : Qt.rgba(0.310, 0.275, 0.898, 0.14)
                    border.width: 1
                    border.color: AppController.activeDirection === "OUT" ? Theme.warning : Theme.accent

                    Label {
                        id: dirLabel
                        anchors.centerIn: parent
                        text: AppController.activeDirection === "OUT" ? qsTr("出门 OUT") : qsTr("进门 IN")
                        color: AppController.activeDirection === "OUT" ? Theme.warning : Theme.accent
                        font.pixelSize: 11
                        font.weight: Font.Bold
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: AppController.canSwitchDirection
                        onClicked: {
                            AppController.wakeScreen()
                            AppController.activeDirection = (AppController.activeDirection === "OUT" ? "IN" : "OUT")
                        }
                    }
                }

                Rectangle {
                    implicitWidth: lockLabel.implicitWidth + 12
                    implicitHeight: 24
                    radius: 12
                    color: AppController.doorUnlocked
                        ? Qt.rgba(0.082, 0.502, 0.239, 0.14)
                        : Qt.rgba(0.333, 0.376, 0.459, 0.12)
                    border.width: 1
                    border.color: AppController.doorUnlocked ? Theme.success : Theme.border

                    Label {
                        id: lockLabel
                        anchors.centerIn: parent
                        text: AppController.doorUnlocked ? qsTr("已开锁") : qsTr("已上锁")
                        color: AppController.doorUnlocked ? Theme.success : Theme.textSecondary
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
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
                readonly property real guideH: preview.paintedRect.height * 0.56
                readonly property real guideW: guideH * 0.78
                x: preview.paintedRect.x + (preview.paintedRect.width - guideW) * 0.5
                y: preview.paintedRect.y + (preview.paintedRect.height - guideH) * 0.44
                width: guideW
                height: guideH
                color: "transparent"
                border.width: 1.5
                border.color: "#804F46E5"
                radius: 10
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
                    x: preview.paintedRect.x + Number(modelData.x) * preview.paintedRect.width
                    y: preview.paintedRect.y + Number(modelData.y) * preview.paintedRect.height
                    width: Number(modelData.w) * preview.paintedRect.width
                    height: Number(modelData.h) * preview.paintedRect.height
                    color: "transparent"
                    border.width: isPrimary ? 2 : 1.5
                    border.color: root.liveBoxColor
                    radius: 6

                    Rectangle {
                        visible: boxDel.isPrimary
                        anchors.left: parent.left
                        anchors.bottom: parent.top
                        anchors.bottomMargin: 4
                        width: Math.min(preview.width - 12, boxBadgeText.implicitWidth + 12)
                        height: boxBadgeText.implicitHeight + 6
                        radius: 6
                        color: root.liveBoxColor

                        Label {
                            id: boxBadgeText
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, preview.width - 24)
                            elide: Text.ElideRight
                            text: {
                                if (AppController.liveLivenessStatus === "MULTI_FACE") {
                                    return qsTr("多人同框 (%1)").arg(AppController.faceCount)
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
                            color: "#ffffff"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }

            Rectangle {
                visible: AppController.cameraActive
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 6
                width: msLabel.implicitWidth + 12
                height: 20
                radius: 10
                color: Qt.rgba(0.094, 0.125, 0.188, 0.72)

                Label {
                    id: msLabel
                    anchors.centerIn: parent
                    text: AppController.inferenceMode === "STANDBY"
                        ? qsTr("待机休眠")
                        : (AppController.latestInferenceMs > 0
                            ? qsTr("%1 ms").arg(Number(AppController.latestInferenceMs).toFixed(0))
                            : qsTr("运行中"))
                    color: "#E2E8F0"
                    font.pixelSize: 10
                    font.weight: Font.Medium
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: !preview.hasFrame
                spacing: 8
                width: parent.width - 24

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: AppController.cameraActive ? AppController.cameraStatusText : qsTr("摄像头未启动")
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                NeuButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: !AppController.cameraActive
                    primary: true
                    implicitHeight: 34
                    text: qsTr("启动人脸识别")
                    onClicked: AppController.toggleCamera()
                }
            }
        }

        NeuPanel {
            Layout.fillWidth: true
            Layout.preferredWidth: root.isPortrait ? -1 : 196
            Layout.preferredHeight: root.isPortrait ? 114 : -1
            Layout.fillHeight: !root.isPortrait
            radius: Theme.radiusMd

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: AppController.cameraActive ? AppController.liveLivenessText : qsTr("点击下方启动识别")
                    color: {
                        if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                            return Theme.danger
                        }
                        if (AppController.liveMatchedName.length > 0 && AppController.doorUnlocked) {
                            return Theme.success
                        }
                        return Theme.textPrimary
                    }
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("相似 %1 · 温度 %2 · 识别 %3")
                        .arg(AppController.liveSimilarity > 0 ? Number(AppController.liveSimilarity).toFixed(2) : "--")
                        .arg(AppController.boardTempText)
                        .arg(AppController.todayAccessCount)
                    color: Theme.textSecondary
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                Item {
                    Layout.fillHeight: true
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: root.isPortrait ? 4 : 2
                    columnSpacing: 6
                    rowSpacing: 6

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 34
                        primary: !AppController.cameraActive
                        active: AppController.cameraActive
                        text: AppController.cameraActive ? qsTr("暂停") : qsTr("启动")
                        onClicked: AppController.toggleCamera()
                    }

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 34
                        enabled: AppController.canSwitchDirection
                        text: AppController.activeDirection === "OUT" ? qsTr("切进门") : qsTr("切出门")
                        onClicked: {
                            AppController.wakeScreen()
                            AppController.activeDirection = (AppController.activeDirection === "OUT" ? "IN" : "OUT")
                        }
                    }

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 34
                        text: qsTr("开锁")
                        onClicked: {
                            AppController.wakeScreen()
                            AppController.remoteTestUnlock()
                        }
                    }

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 34
                        text: qsTr("更多")
                        onClicked: {
                            AppController.wakeScreen()
                            root.showSettingsPopup = true
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        visible: root.showSettingsPopup
        anchors.fill: parent
        color: Qt.rgba(0.11, 0.14, 0.21, 0.65)
        z: 50

        MouseArea {
            anchors.fill: parent
            onClicked: root.showSettingsPopup = false
        }

        NeuPanel {
            anchors.centerIn: parent
            width: Math.min(parent.width - 20, 300)
            height: Math.min(parent.height - 20, 380)
            radius: Theme.radiusMd

            MouseArea {
                anchors.fill: parent
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("闸机参数与配对")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }
                    Item { Layout.fillWidth: true }
                    NeuButton {
                        implicitWidth: 56
                        implicitHeight: 28
                        text: qsTr("关闭")
                        onClicked: root.showSettingsPopup = false
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.paired
                        ? qsTr("已配对: %1 · 底库 %2 人 · 待传 %3")
                              .arg(AppController.deviceCode)
                              .arg(AppController.personCount)
                              .arg(AppController.pendingOutboxCount)
                        : qsTr("未配对 · 配对码: %1")
                              .arg(AppController.pairingCode.length > 0 ? AppController.pairingCode : qsTr("申请中"))
                    color: AppController.paired ? Theme.success : Theme.warning
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }

                NeuTextField {
                    id: compactHubField
                    Layout.fillWidth: true
                    implicitHeight: 34
                    text: AppController.hubUrl
                    placeholderText: qsTr("Hub 地址 http://IP:8080")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 32
                        primary: true
                        text: qsTr("保存Hub")
                        onClicked: AppController.hubUrl = compactHubField.text
                    }

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 32
                        text: AppController.paired ? qsTr("同步底库") : qsTr("刷配对码")
                        onClicked: AppController.paired ? AppController.syncNow() : AppController.requestPairing()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        Layout.fillWidth: true
                        text: AppController.smartSleepEnabled
                            ? qsTr("智能熄屏: %1 秒无画面人脸").arg(AppController.screenOffDelaySec)
                            : qsTr("智能熄屏: 已关闭")
                        color: Theme.textBody
                        font.pixelSize: 12
                    }

                    NeuButton {
                        implicitWidth: 68
                        implicitHeight: 30
                        active: AppController.smartSleepEnabled
                        text: AppController.smartSleepEnabled ? qsTr("已开启") : qsTr("已关闭")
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

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 32
                        text: qsTr("立即熄屏测试")
                        onClicked: {
                            root.showSettingsPopup = false
                            AppController.sleepScreenNow()
                        }
                    }

                    NeuButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitWidth: 0
                        implicitHeight: 32
                        text: qsTr("模拟出门按钮")
                        onClicked: AppController.triggerExitButton()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.engineSummary
                    color: Theme.textSecondary
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: AppController.syncStatusText
                    color: Theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Item { Layout.fillHeight: true }
            }
        }
    }
}
