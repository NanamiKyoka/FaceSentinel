pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

ApplicationWindow {
    id: window

    property int currentTabIndex: 0
    property bool sidebarCollapsed: false
    property bool paletteOpen: false
    property string paletteQuery: ""
    property string clockText: Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm:ss")

    readonly property bool compactGateMode: AppController.kioskMode || width < 680 || height < 560
    readonly property var navItems: [
        { title: qsTr("实时识别监控"), glyph: "01", badge: AppController.cameraActive ? qsTr("运行") : "" },
        { title: qsTr("通行记录与底库"), glyph: "02", badge: String(AppController.personCount) },
        { title: qsTr("设备配对与门禁"), glyph: "03", badge: AppController.paired ? (AppController.hubOnline ? qsTr("在线") : qsTr("离线")) : qsTr("待配") }
    ]

    function openCommandPalette() {
        paletteQuery = ""
        paletteOpen = true
        paletteInput.forceActiveFocus()
    }

    function closeCommandPalette() {
        paletteOpen = false
        paletteQuery = ""
    }

    readonly property var allCommands: [
        { key: "nav_monitor", title: qsTr("前往：实时识别监控"), hint: "01", enabled: true },
        { key: "nav_records", title: qsTr("前往：通行记录与底库"), hint: "02", enabled: true },
        { key: "nav_device", title: qsTr("前往：设备配对与门禁"), hint: "03", enabled: true },
        { key: "toggle_cam", title: AppController.cameraActive ? qsTr("暂停摄像头采集与推理") : qsTr("启动实时视觉采集"), hint: "CAM", enabled: true },
        { key: "sync_now", title: qsTr("立即增量同步底库"), hint: "SYNC", enabled: AppController.paired },
        { key: "flush_outbox", title: qsTr("立即补传待同步通行记录"), hint: "LOG", enabled: AppController.paired && AppController.pendingOutboxCount > 0 },
        { key: "toggle_theme", title: Theme.darkMode ? qsTr("切换至浅色温润纸感主题") : qsTr("切换至暖石墨暗色主题"), hint: "THEME", enabled: true },
        { key: "toggle_sidebar", title: window.sidebarCollapsed ? qsTr("展开左侧导航栏") : qsTr("折叠左侧导航栏"), hint: "NAV", enabled: true },
        { key: "sleep_now", title: qsTr("立即进入熄屏待机"), hint: "SLEEP", enabled: true }
    ]

    readonly property var filteredCommands: {
        const q = paletteQuery.trim().toLowerCase()
        if (q.length === 0) {
            return allCommands
        }
        return allCommands.filter(function(item) {
            return item.title.toLowerCase().indexOf(q) !== -1 || item.hint.toLowerCase().indexOf(q) !== -1
        })
    }

    function runCommand(cmdKey) {
        switch (cmdKey) {
        case "nav_monitor": currentTabIndex = 0; break
        case "nav_records": currentTabIndex = 1; break
        case "nav_device": currentTabIndex = 2; break
        case "toggle_cam": AppController.toggleCamera(); break
        case "sync_now": AppController.syncNow(); break
        case "flush_outbox": AppController.flushOutboxNow(); break
        case "toggle_theme": Theme.toggleTheme(); break
        case "toggle_sidebar": sidebarCollapsed = !sidebarCollapsed; break
        case "sleep_now": AppController.sleepScreenNow(); break
        }
        closeCommandPalette()
    }

    width: AppController.kioskMode ? 320 : 1280
    height: AppController.kioskMode ? 480 : 720
    visibility: AppController.kioskMode ? Window.FullScreen : Window.AutomaticVisibility
    visible: true
    title: AppController.paired
        ? qsTr("FaceSentinel · %1 (%2)").arg(AppController.deviceCode).arg(AppController.deviceDirection)
        : (AppController.instanceId.length > 0
            ? qsTr("FaceSentinel · 门禁终端 [%1]").arg(AppController.instanceId)
            : qsTr("FaceSentinel · 边缘门禁终端"))
    color: Theme.canvas
    font.family: Theme.fontSans
    font.hintingPreference: Font.PreferFullHinting

    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: window.clockText = Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm:ss")
    }

    Shortcut {
        sequence: "Ctrl+K"
        enabled: !window.compactGateMode
        onActivated: window.paletteOpen ? window.closeCommandPalette() : window.openCommandPalette()
    }

    GateView {
        anchors.fill: parent
        visible: window.compactGateMode
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        visible: !window.compactGateMode

        Rectangle {
            id: sidebar
            Layout.preferredWidth: window.sidebarCollapsed ? Theme.sidebarCollapsed : Theme.sidebarExpanded
            Layout.fillHeight: true
            color: Theme.canvas

            Behavior on Layout.preferredWidth {
                NumberAnimation { duration: Theme.motionStandard; easing.type: Easing.OutCubic }
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                spacing: Theme.spaceXs

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    Layout.leftMargin: window.sidebarCollapsed ? 0 : 6
                    Layout.rightMargin: window.sidebarCollapsed ? 0 : 2
                    spacing: Theme.spaceSm

                    Rectangle {
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        Layout.alignment: window.sidebarCollapsed ? Qt.AlignHCenter : Qt.AlignVCenter
                        radius: Theme.radiusSm
                        color: Theme.accentPrimary
                        visible: !window.sidebarCollapsed

                        Label {
                            anchors.centerIn: parent
                            text: "FS"
                            color: Theme.accentFg
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        visible: !window.sidebarCollapsed

                        Label {
                            text: qsTr("FaceSentinel")
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        Label {
                            text: AppController.paired
                                ? qsTr("v%1 · %2").arg(AppController.appVersion).arg(AppController.deviceCode)
                                : qsTr("v%1 · 未配对").arg(AppController.appVersion)
                            color: Theme.inkSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }

                    AppButton {
                        variant: "ghost"
                        compact: true
                        monospace: true
                        implicitWidth: 34
                        implicitHeight: 34
                        Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
                        text: window.sidebarCollapsed ? ">>" : "<<"
                        onClicked: window.sidebarCollapsed = !window.sidebarCollapsed
                    }
                }

                HairlineDivider {
                    Layout.topMargin: Theme.spaceXs
                    Layout.bottomMargin: Theme.spaceSm
                }

                Repeater {
                    model: window.navItems

                    delegate: NavButton {
                        id: navDel
                        required property int index
                        required property var modelData
                        text: navDel.modelData.title
                        iconGlyph: navDel.modelData.glyph
                        badgeText: navDel.modelData.badge
                        collapsed: window.sidebarCollapsed
                        active: window.currentTabIndex === navDel.index
                        onClicked: window.currentTabIndex = navDel.index
                    }
                }

                Item {
                    Layout.fillHeight: true
                }

                Rectangle {
                    visible: !window.sidebarCollapsed
                    Layout.fillWidth: true
                    implicitHeight: envCol.implicitHeight + 20
                    radius: Theme.radiusMd
                    color: Theme.surfaceSubtle
                    border.width: 1
                    border.color: Theme.borderSubtle

                    ColumnLayout {
                        id: envCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4

                        Label {
                            Layout.fillWidth: true
                            text: AppController.platformLabel
                            color: Theme.inkPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.textMeta
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                Layout.preferredWidth: 6
                                Layout.preferredHeight: 6
                                radius: 3
                                color: AppController.hubOnline ? Theme.statusSuccess : Theme.statusWarning
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("%1 · MQTT %2")
                                    .arg(AppController.hubOnline ? qsTr("中心在线") : qsTr("离线自治"))
                                    .arg(AppController.mqttConnected ? qsTr("已连") : qsTr("断开"))
                                color: Theme.inkSecondary
                                font.family: Theme.fontMono
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("门禁: %1").arg(AppController.doorStatusText)
                            color: AppController.doorAlarmActive
                                ? Theme.statusDanger
                                : (AppController.doorUnlocked ? Theme.statusSuccess : Theme.inkSecondary)
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("TEMP %1 · OUTBOX %2")
                                .arg(AppController.boardTempText)
                                .arg(AppController.pendingOutboxCount)
                            color: Theme.inkMuted
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        HairlineDivider {
            vertical: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.topbarHeight
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceLg
                    anchors.rightMargin: Theme.spaceLg
                    spacing: Theme.spaceSm

                    Label {
                        text: qsTr("门禁工作区")
                        color: Theme.inkSecondary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.textTable
                    }

                    Label {
                        text: "/"
                        color: Theme.inkMuted
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.textTable
                    }

                    Label {
                        text: window.navItems[window.currentTabIndex].title
                        color: Theme.inkPrimary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.textTable
                        font.weight: Font.DemiBold
                    }

                    StatusBadge {
                        visible: AppController.paired
                        label: qsTr("%1 · %2").arg(AppController.deviceCode).arg(AppController.activeDirection)
                        variant: "accent"
                        monospace: true
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    StatusBadge {
                        label: AppController.doorStatusText
                        variant: AppController.doorAlarmActive
                            ? "danger"
                            : (AppController.doorUnlocked ? "success" : "neutral")
                    }

                    Label {
                        text: window.clockText
                        color: Theme.inkSecondary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.textMeta
                        Layout.leftMargin: Theme.spaceXs
                    }

                    AppButton {
                        text: qsTr("指令 Ctrl+K")
                        compact: true
                        monospace: true
                        variant: "secondary"
                        onClicked: window.openCommandPalette()
                    }

                    AppButton {
                        text: Theme.darkMode ? qsTr("纸感浅色") : qsTr("暖墨暗色")
                        compact: true
                        variant: "ghost"
                        onClicked: Theme.toggleTheme()
                    }
                }
            }

            HairlineDivider {}

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                StackLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceLg
                    currentIndex: window.currentTabIndex

                    MonitorView {}
                    RecordsView {}
                    DeviceView {}
                }
            }
        }
    }

    Item {
        anchors.fill: parent
        z: 950
        visible: window.paletteOpen
        Keys.onEscapePressed: window.closeCommandPalette()

        Rectangle {
            anchors.fill: parent
            color: Theme.backdropInk

            MouseArea {
                anchors.fill: parent
                onClicked: window.closeCommandPalette()
            }
        }

        Rectangle {
            width: Math.min(520, parent.width - 48)
            height: Math.min(440, paletteCol.implicitHeight + 2)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 84
            radius: Theme.radiusLg
            color: Theme.surface
            border.width: 1
            border.color: Theme.borderStrong

            MouseArea {
                anchors.fill: parent
                onPressed: function(mouse) { mouse.accepted = true }
            }

            ColumnLayout {
                id: paletteCol
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                AppInput {
                    id: paletteInput
                    Layout.fillWidth: true
                    Layout.margins: 12
                    placeholderText: qsTr("输入命令关键词（监控 / 同步 / 主题 / 采集）...")
                    text: window.paletteQuery
                    onTextChanged: window.paletteQuery = text
                    Keys.onEscapePressed: window.closeCommandPalette()
                    Keys.onReturnPressed: {
                        if (window.filteredCommands.length > 0 && window.filteredCommands[0].enabled) {
                            window.runCommand(window.filteredCommands[0].key)
                        }
                    }
                }

                HairlineDivider {}

                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(340, contentHeight)
                    clip: true
                    model: window.filteredCommands

                    delegate: Rectangle {
                        id: cmdRow
                        required property var modelData
                        width: ListView.view.width
                        height: Theme.rowHeight
                        color: cmdMouse.containsMouse && modelData.enabled ? Theme.surfaceRowHover : Theme.surface

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: Theme.spaceSm

                            Label {
                                Layout.fillWidth: true
                                text: cmdRow.modelData.title
                                color: cmdRow.modelData.enabled ? Theme.inkPrimary : Theme.inkMuted
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textTable
                            }

                            Rectangle {
                                implicitWidth: hintLbl.implicitWidth + 12
                                implicitHeight: 22
                                radius: Theme.radiusSm
                                color: Theme.surfaceSubtle
                                border.width: 1
                                border.color: Theme.borderSubtle

                                Label {
                                    id: hintLbl
                                    anchors.centerIn: parent
                                    text: cmdRow.modelData.hint
                                    color: Theme.inkSecondary
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                }
                            }
                        }

                        HairlineDivider {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                        }

                        MouseArea {
                            id: cmdMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: cmdRow.modelData.enabled
                            onClicked: window.runCommand(cmdRow.modelData.key)
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        z: 999
        color: Theme.standbyCanvas
        visible: AppController.screenOff

        ColumnLayout {
            anchors.centerIn: parent
            spacing: 10

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: window.clockText
                color: "#F2F0E9"
                font.family: Theme.fontMono
                font.pixelSize: 28
                font.weight: Font.DemiBold
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("智能熄屏待机中 · 靠近摄像头或轻触屏幕唤醒")
                color: "#A6A298"
                font.family: Theme.fontSans
                font.pixelSize: Theme.textBase
            }
        }

        MouseArea {
            anchors.fill: parent
            onPressed: AppController.wakeScreen()
        }
    }
}
