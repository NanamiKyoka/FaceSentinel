import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FaceSentinel.UI

Rectangle {
    id: root

    property string label: ""
    property string variant: "neutral" // "success" | "warning" | "danger" | "info" | "accent" | "neutral"
    property bool monospace: false

    readonly property color dotColor: {
        switch (variant) {
        case "success": return Theme.statusSuccess
        case "warning": return Theme.statusWarning
        case "danger": return Theme.statusDanger
        case "info": return Theme.statusInfo
        case "accent": return Theme.accentPrimary
        default: return Theme.inkSecondary
        }
    }

    readonly property color resolvedBg: {
        switch (variant) {
        case "success": return Theme.statusSuccessBg
        case "warning": return Theme.statusWarningBg
        case "danger": return Theme.statusDangerBg
        case "info": return Theme.statusInfoBg
        case "accent": return Theme.accentSoft
        default: return Theme.surfaceSubtle
        }
    }

    readonly property color resolvedBorder: {
        switch (variant) {
        case "success": return Theme.statusSuccessBorder
        case "warning": return Theme.statusWarningBorder
        case "danger": return Theme.statusDangerBorder
        case "info": return Theme.statusInfoBorder
        case "accent": return Qt.rgba(Theme.accentPrimary.r, Theme.accentPrimary.g, Theme.accentPrimary.b, 0.24)
        default: return Theme.borderSubtle
        }
    }

    readonly property color resolvedText: {
        switch (variant) {
        case "success": return Theme.statusSuccess
        case "warning": return Theme.statusWarning
        case "danger": return Theme.statusDanger
        case "info": return Theme.statusInfo
        case "accent": return Theme.accentPrimary
        default: return Theme.inkSecondary
        }
    }

    implicitWidth: badgeRow.implicitWidth + 16
    implicitHeight: 24
    radius: Theme.radiusSm
    color: resolvedBg
    border.width: 1
    border.color: resolvedBorder

    RowLayout {
        id: badgeRow
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            Layout.preferredWidth: 6
            Layout.preferredHeight: 6
            radius: 3
            color: root.dotColor
        }

        Label {
            text: root.label
            color: root.resolvedText
            font.family: root.monospace ? Theme.fontMono : Theme.fontSans
            font.pixelSize: Theme.textMeta
            font.weight: Font.Medium
        }
    }
}
