pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Item {
    id: root

    property int subTab: 0 // 0 = 通行记录与 Outbox, 1 = 本地授权底库
    property string searchQuery: ""
    property string logFilter: "ALL" // "ALL" | "PENDING" | "SYNCED" | "SPOOF"
    property var selectedRecord: null
    property string selectedType: "" // "log" | "person"

    readonly property var filteredLogs: {
        const list = AppController.recentLogs || []
        const q = searchQuery.trim().toLowerCase()
        return list.filter(function(item) {
            if (logFilter === "PENDING" && item.syncState === 1) return false
            if (logFilter === "SYNCED" && item.syncState !== 1) return false
            if (logFilter === "SPOOF" && item.livenessStatus === "REAL") return false
            if (q.length === 0) return true
            const name = String(item.personName || "").toLowerCase()
            const evt = String(item.eventType || "").toLowerCase()
            const ts = String(item.createdAt || "").toLowerCase()
            return name.indexOf(q) !== -1 || evt.indexOf(q) !== -1 || ts.indexOf(q) !== -1
        })
    }

    readonly property var filteredPersons: {
        const list = AppController.personsList || []
        const q = searchQuery.trim().toLowerCase()
        if (q.length === 0) return list
        return list.filter(function(item) {
            const name = String(item.name || "").toLowerCase()
            const code = String(item.employeeCode || "").toLowerCase()
            const dept = String(item.department || "").toLowerCase()
            return name.indexOf(q) !== -1 || code.indexOf(q) !== -1 || dept.indexOf(q) !== -1
        })
    }

    function openLogDrawer(item) {
        selectedType = "log"
        selectedRecord = item
        detailDrawer.open = true
    }

    function openPersonDrawer(item) {
        selectedType = "person"
        selectedRecord = item
        detailDrawer.open = true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceMd

        MetricStrip {
            Layout.fillWidth: true
            items: [
                {
                    label: qsTr("本地底库人数"),
                    value: String(AppController.personCount),
                    meta: qsTr("SYNC SEQ %1").arg(AppController.lastSyncSeq),
                    tone: "accent"
                },
                {
                    label: qsTr("最近流水缓存"),
                    value: String((AppController.recentLogs || []).length),
                    meta: qsTr("今日比对 %1 次").arg(AppController.todayAccessCount),
                    tone: "default"
                },
                {
                    label: qsTr("Outbox 待补传"),
                    value: String(AppController.pendingOutboxCount),
                    meta: AppController.hubOnline ? qsTr("中心通道就绪") : qsTr("离线本地暂存"),
                    tone: AppController.pendingOutboxCount > 0 ? "warning" : "success"
                },
                {
                    label: qsTr("数据库状态"),
                    value: AppController.dbReady ? "READY" : "OFFLINE",
                    meta: AppController.paired ? AppController.deviceCode : qsTr("未配对"),
                    tone: AppController.dbReady ? "success" : "danger"
                }
            ]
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
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 60

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        spacing: Theme.spaceSm

                        Rectangle {
                            implicitWidth: segRow.implicitWidth + 6
                            implicitHeight: 34
                            radius: Theme.radiusMd
                            color: Theme.surfaceSubtle
                            border.width: 1
                            border.color: Theme.borderSubtle

                            RowLayout {
                                id: segRow
                                anchors.centerIn: parent
                                spacing: 4

                                AppButton {
                                    text: qsTr("通行记录 (%1)").arg((AppController.recentLogs || []).length)
                                    compact: true
                                    variant: root.subTab === 0 ? "secondary" : "ghost"
                                    active: root.subTab === 0
                                    onClicked: {
                                        root.subTab = 0
                                        root.searchQuery = ""
                                    }
                                }

                                AppButton {
                                    text: qsTr("授权底库 (%1)").arg(AppController.personCount)
                                    compact: true
                                    variant: root.subTab === 1 ? "secondary" : "ghost"
                                    active: root.subTab === 1
                                    onClicked: {
                                        root.subTab = 1
                                        root.searchQuery = ""
                                    }
                                }
                            }
                        }

                        AppInput {
                            Layout.preferredWidth: 240
                            compact: true
                            placeholderText: root.subTab === 0 ? qsTr("搜索姓名 / 事件 / 时间...") : qsTr("搜索姓名 / 学工号 / 宿舍...")
                            text: root.searchQuery
                            onTextChanged: root.searchQuery = text
                        }

                        RowLayout {
                            visible: root.subTab === 0
                            spacing: 4

                            AppButton {
                                text: qsTr("全部")
                                compact: true
                                variant: "ghost"
                                active: root.logFilter === "ALL"
                                onClicked: root.logFilter = "ALL"
                            }
                            AppButton {
                                text: qsTr("待补传")
                                compact: true
                                variant: "ghost"
                                active: root.logFilter === "PENDING"
                                onClicked: root.logFilter = "PENDING"
                            }
                            AppButton {
                                text: qsTr("异常拦截")
                                compact: true
                                variant: "ghost"
                                active: root.logFilter === "SPOOF"
                                onClicked: root.logFilter = "SPOOF"
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                        }

                        AppButton {
                            text: qsTr("刷新本地视图")
                            compact: true
                            variant: "secondary"
                            onClicked: AppController.refreshDashboard()
                        }

                        AppButton {
                            visible: root.subTab === 0
                            text: qsTr("立即补传 (%1)").arg(AppController.pendingOutboxCount)
                            compact: true
                            variant: "primary"
                            enabled: AppController.paired && AppController.pendingOutboxCount > 0
                            onClicked: AppController.flushOutboxNow()
                        }

                        AppButton {
                            visible: root.subTab === 1
                            text: qsTr("拉取增量同步")
                            compact: true
                            variant: "primary"
                            enabled: AppController.paired
                            onClicked: AppController.syncNow()
                        }
                    }
                }

                HairlineDivider {}

                // Table Header
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.tableHeaderHeight
                    color: Theme.surfaceHeader

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        spacing: Theme.spaceSm
                        visible: root.subTab === 0

                        Label { Layout.preferredWidth: 160; text: qsTr("通行时间"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.fillWidth: true; text: qsTr("识别对象"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 110; text: qsTr("通道 / 事件"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 96; text: qsTr("活体结果"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 72; horizontalAlignment: Text.AlignRight; text: qsTr("活体分"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 72; horizontalAlignment: Text.AlignRight; text: qsTr("相似度"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 88; text: qsTr("同步状态"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight; text: qsTr("详情"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        spacing: Theme.spaceSm
                        visible: root.subTab === 1

                        Label { Layout.preferredWidth: 140; text: qsTr("学号 / 工号"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 160; text: qsTr("姓名"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.fillWidth: true; text: qsTr("人员类型 / 宿舍信息"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 80; horizontalAlignment: Text.AlignRight; text: qsTr("特征数量"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 96; text: qsTr("来源状态"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                        Label { Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight; text: qsTr("详情"); color: Theme.inkSecondary; font.pixelSize: Theme.textMeta; font.weight: Font.Medium }
                    }
                }

                HairlineDivider {}

                // Logs Table Body
                ListView {
                    visible: root.subTab === 0 && root.filteredLogs.length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.filteredLogs

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: logRow
                        required property var modelData
                        width: ListView.view.width
                        height: Theme.rowHeight
                        color: logMouse.containsMouse ? Theme.surfaceRowHover : Theme.surface

                        Behavior on color {
                            ColorAnimation { duration: Theme.motionFast }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceMd
                            anchors.rightMargin: Theme.spaceMd
                            spacing: Theme.spaceSm

                            Label {
                                Layout.preferredWidth: 160
                                text: logRow.modelData.createdAt || "--"
                                color: Theme.inkSecondary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                text: logRow.modelData.personName || qsTr("未匹配人员")
                                color: Theme.inkPrimary
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textTable
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.preferredWidth: 110
                                text: qsTr("%1 · %2").arg(logRow.modelData.direction || "--").arg(logRow.modelData.eventType || "--")
                                color: Theme.inkSecondary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textMeta
                                elide: Text.ElideRight
                            }

                            Item {
                                Layout.preferredWidth: 96
                                Layout.fillHeight: true

                                StatusBadge {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    label: logRow.modelData.livenessStatus || "--"
                                    variant: logRow.modelData.livenessStatus === "REAL" ? "success" : "danger"
                                    monospace: true
                                }
                            }

                            Label {
                                Layout.preferredWidth: 72
                                horizontalAlignment: Text.AlignRight
                                text: Number(logRow.modelData.livenessScore || 0).toFixed(2)
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                            }

                            Label {
                                Layout.preferredWidth: 72
                                horizontalAlignment: Text.AlignRight
                                text: Number(logRow.modelData.similarityScore || 0).toFixed(2)
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                            }

                            Item {
                                Layout.preferredWidth: 88
                                Layout.fillHeight: true

                                StatusBadge {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    label: logRow.modelData.syncState === 1 ? qsTr("已同步") : qsTr("待补传")
                                    variant: logRow.modelData.syncState === 1 ? "success" : "warning"
                                }
                            }

                            Label {
                                Layout.preferredWidth: 48
                                horizontalAlignment: Text.AlignRight
                                text: "···"
                                color: logMouse.containsMouse ? Theme.accentPrimary : Theme.inkMuted
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textBase
                            }
                        }

                        HairlineDivider {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                        }

                        MouseArea {
                            id: logMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: root.openLogDrawer(logRow.modelData)
                        }
                    }
                }

                // Persons Table Body
                ListView {
                    visible: root.subTab === 1 && root.filteredPersons.length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.filteredPersons

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: personRow
                        required property var modelData
                        width: ListView.view.width
                        height: Theme.rowHeight
                        color: personMouse.containsMouse ? Theme.surfaceRowHover : Theme.surface

                        Behavior on color {
                            ColorAnimation { duration: Theme.motionFast }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceMd
                            anchors.rightMargin: Theme.spaceMd
                            spacing: Theme.spaceSm

                            Label {
                                Layout.preferredWidth: 140
                                text: personRow.modelData.employeeCode || "-"
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.preferredWidth: 160
                                text: personRow.modelData.name || "-"
                                color: Theme.inkPrimary
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textTable
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                text: personRow.modelData.department || "-"
                                color: Theme.inkSecondary
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.textTable
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.preferredWidth: 80
                                horizontalAlignment: Text.AlignRight
                                text: String(personRow.modelData.embeddingCount || 0)
                                color: Theme.inkPrimary
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textTable
                            }

                            Item {
                                Layout.preferredWidth: 96
                                Layout.fillHeight: true

                                StatusBadge {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    label: qsTr("云端下发")
                                    variant: "accent"
                                }
                            }

                            Label {
                                Layout.preferredWidth: 48
                                horizontalAlignment: Text.AlignRight
                                text: "···"
                                color: personMouse.containsMouse ? Theme.accentPrimary : Theme.inkMuted
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.textBase
                            }
                        }

                        HairlineDivider {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                        }

                        MouseArea {
                            id: personMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: root.openPersonDrawer(personRow.modelData)
                        }
                    }
                }

                // Empty State
                Item {
                    visible: (root.subTab === 0 && root.filteredLogs.length === 0)
                          || (root.subTab === 1 && root.filteredPersons.length === 0)
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: Theme.spaceSm

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: root.subTab === 0
                                ? qsTr("暂无符合条件的本地通行记录")
                                : qsTr("本地尚未缓存授权人员底库")
                            color: Theme.inkSecondary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.textBase
                        }

                        AppButton {
                            Layout.alignment: Qt.AlignHCenter
                            compact: true
                            variant: "secondary"
                            text: root.searchQuery.length > 0 || root.logFilter !== "ALL"
                                ? qsTr("清除筛选条件")
                                : (AppController.paired ? qsTr("立即从中心同步") : qsTr("刷新数据"))
                            onClicked: {
                                if (root.searchQuery.length > 0 || root.logFilter !== "ALL") {
                                    root.searchQuery = ""
                                    root.logFilter = "ALL"
                                } else if (AppController.paired) {
                                    AppController.syncNow()
                                } else {
                                    AppController.refreshDashboard()
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    SideDrawer {
        id: detailDrawer
        title: root.selectedType === "log"
            ? (root.selectedRecord ? (root.selectedRecord.personName || qsTr("通行记录详情")) : "")
            : (root.selectedRecord ? (root.selectedRecord.name || qsTr("人员底库详情")) : "")
        subtitle: root.selectedType === "log"
            ? (root.selectedRecord ? String(root.selectedRecord.logUuid || "") : "")
            : (root.selectedRecord ? String(root.selectedRecord.personUuid || "") : "")

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm
            visible: root.selectedType === "log" && root.selectedRecord !== null

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                StatusBadge {
                    visible: root.selectedRecord !== null
                    label: root.selectedRecord ? (root.selectedRecord.livenessStatus || "--") : ""
                    variant: root.selectedRecord && root.selectedRecord.livenessStatus === "REAL" ? "success" : "danger"
                    monospace: true
                }

                StatusBadge {
                    visible: root.selectedRecord !== null
                    label: root.selectedRecord && root.selectedRecord.syncState === 1 ? qsTr("已同步至中心") : qsTr("等待 Outbox 补传")
                    variant: root.selectedRecord && root.selectedRecord.syncState === 1 ? "success" : "warning"
                }
            }

            HairlineDivider {
                Layout.topMargin: Theme.spaceXs
                Layout.bottomMargin: Theme.spaceXs
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: Theme.spaceMd
                rowSpacing: 10

                Label { text: qsTr("记录 UUID"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.logUuid || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textMeta
                    wrapMode: Text.WrapAnywhere
                }

                Label { text: qsTr("人员 UUID"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.personUuid || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textMeta
                    wrapMode: Text.WrapAnywhere
                }

                Label { text: qsTr("通行时间"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.createdAt || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("通道 / 事件"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? qsTr("%1 · %2").arg(root.selectedRecord.direction || "-").arg(root.selectedRecord.eventType || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("活体得分"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? Number(root.selectedRecord.livenessScore || 0).toFixed(4) : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("特征相似度"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? Number(root.selectedRecord.similarityScore || 0).toFixed(4) : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm
            visible: root.selectedType === "person" && root.selectedRecord !== null

            StatusBadge {
                label: qsTr("本门有效授权")
                variant: "accent"
            }

            HairlineDivider {
                Layout.topMargin: Theme.spaceXs
                Layout.bottomMargin: Theme.spaceXs
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: Theme.spaceMd
                rowSpacing: 10

                Label { text: qsTr("人员 UUID"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.personUuid || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textMeta
                    wrapMode: Text.WrapAnywhere
                }

                Label { text: qsTr("学号 / 工号"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.employeeCode || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("人员类型 / 宿舍"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.department || "-") : "-"
                    color: Theme.inkPrimary
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("人脸特征向量数"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord ? String(root.selectedRecord.embeddingCount || 0) : "0"
                    color: Theme.inkPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textTable
                }

                Label { text: qsTr("有效期时间戳"); color: Theme.inkSecondary; font.pixelSize: Theme.textTable }
                Label {
                    Layout.fillWidth: true
                    text: root.selectedRecord
                        ? qsTr("%1 ~ %2").arg(root.selectedRecord.validFrom || 0).arg(root.selectedRecord.validTo || 0)
                        : "-"
                    color: Theme.inkSecondary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.textMeta
                }
            }
        }
    }
}
