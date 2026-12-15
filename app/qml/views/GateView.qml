pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property string clockText: Qt.formatDateTime(new Date(), "HH:mm:ss")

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

    Timer {
        interval: 1000
        running: root.visible
        repeat: true
        onTriggered: root.clockText = Qt.formatDateTime(new Date(), "HH:mm:ss")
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
        color: Theme.canvas

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8

            // Top Precision Status Bar
            Rectangle {
                id: topHud
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                radius: Theme.radiusMd
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 6

                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: AppController.cameraActive
                            ? (AppController.hubOnline ? Theme.statusSuccess : Theme.statusInfo)
                            : Theme.statusWarning
                    }

                    Label {
                        Layout.fillWidth: true
                        text: AppController.paired
                            ? AppController.deviceCode
                            : qsTr("底库 %1 人").arg(AppController.personCount)
                        color: Theme.inkPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.textTable
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    StatusBadge {
                        label: AppController.activeDirection === "OUT" ? qsTr("出门") : qsTr("进门")
                        variant: AppController.activeDirection === "OUT" ? "warning" : "accent"
                    }

                    StatusBadge {
                        label: AppController.doorUnlocked ? qsTr("已开锁") : qsTr("已上锁")
                        variant: AppController.doorAlarmActive
                            ? "danger"
                            : (AppController.doorUnlocked ? "success" : "neutral")
                    }
                }
            }

            // Pairing Code Strip (if unpaired)
            Rectangle {
                visible: !AppController.paired && AppController.pairingCode.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                radius: Theme.radiusSm
                color: Theme.statusWarningBg
                border.width: 1
                border.color: Theme.statusWarningBorder

                Label {
                    anchors.centerIn: parent
                    text: qsTr("配对码: %1").arg(AppController.pairingCode)
                    color: Theme.statusWarning
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textBase
                    font.weight: Font.Bold
                }
            }

            // Camera Frame Well
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: AppController.softwareRenderer ? 0 : Theme.radiusMd
                color: Theme.cameraWell
                border.width: 1
                border.color: Theme.borderSubtle
                clip: true

                CameraPreviewItem {
                    id: preview
                    anchors.fill: parent
                    fillCrop: true
                    onWidthChanged: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
                    onHeightChanged: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
                    Component.onCompleted: if (root.visible && width > 0 && height > 0) AppController.setPreviewViewport(Math.round(width), Math.round(height), fillCrop)
                }

                Rectangle {
                    visible: AppController.cameraActive && preview.hasFrame
                    readonly property real guideH: Math.min(parent.height * 0.56, parent.width * 0.82)
                    readonly property real guideW: guideH * 0.78
                    x: Math.round((parent.width - guideW) * 0.5)
                    y: Math.round((parent.height - guideH) * 0.44)
                    width: Math.round(guideW)
                    height: Math.round(guideH)
                    color: "transparent"
                    border.width: 1
                    border.color: AppController.softwareRenderer ? Theme.accentPrimary : Qt.rgba(Theme.accentPrimary.r, Theme.accentPrimary.g, Theme.accentPrimary.b, 0.65)
                    radius: AppController.softwareRenderer ? 0 : Theme.radiusLg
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
                        radius: Theme.radiusSm

                        Rectangle {
                            visible: boxDel.isPrimary
                            x: 0
                            y: parent.y > 32 ? -28 : 4
                            width: Math.min(parent.parent.width - 16, boxLabel.implicitWidth + 14)
                            height: 24
                            radius: Theme.radiusSm
                            color: root.liveBoxColor

                            Label {
                                id: boxLabel
                                anchors.centerIn: parent
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textMeta
                                font.weight: Font.DemiBold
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
                    width: parent.width - 24
                    spacing: 6

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: AppController.cameraActive ? AppController.cameraStatusText : qsTr("摄像头已停止（请在管理端开启）")
                        color: "#F2F0E9"
                        font.pixelSize: Theme.textBase
                        font.weight: Font.DemiBold
                    }
                }
            }

            // Bottom Verification & Telemetry Strip
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: bottomCol.implicitHeight + 16
                radius: Theme.radiusMd
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                ColumnLayout {
                    id: bottomCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: root.liveBoxColor
                        }

                        Label {
                            Layout.fillWidth: true
                            text: AppController.cameraActive ? AppController.liveLivenessText : qsTr("摄像头已暂停")
                            color: {
                                if (AppController.liveLivenessStatus === "PAPER_SPOOF" || AppController.liveLivenessStatus === "SCREEN_SPOOF") {
                                    return Theme.statusDanger
                                }
                                if (AppController.liveMatchedName.length > 0 && AppController.doorUnlocked) {
                                    return Theme.statusSuccess
                                }
                                return Theme.inkPrimary
                            }
                            font.family: Theme.fontSans
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        AppButton {
                            visible: AppController.canSwitchDirection
                            compact: false
                            implicitWidth: 68
                            text: AppController.activeDirection === "OUT" ? qsTr("切进门") : qsTr("切出门")
                            onClicked: AppController.activeDirection = (AppController.activeDirection === "OUT" ? "IN" : "OUT")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            Layout.fillWidth: true
                            text: {
                                const simStr = AppController.liveSimilarity > 0 ? Number(AppController.liveSimilarity).toFixed(2) : "--"
                                const msStr = AppController.inferenceMode === "STANDBY"
                                    ? qsTr("待机")
                                    : (AppController.latestInferenceMs > 0 ? qsTr("%1ms").arg(Number(AppController.latestInferenceMs).toFixed(0)) : "--")
                                return qsTr("SIM %1 · %2 · %3").arg(simStr).arg(msStr).arg(AppController.boardTempText)
                            }
                            color: Theme.inkSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                            elide: Text.ElideRight
                        }

                        Label {
                            text: root.clockText
                            color: Theme.inkMuted
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.textMeta
                        }
                    }
                }
            }
        }
    }
}
