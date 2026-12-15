import QtQuick
import QtQuick.Controls.Basic
import FaceSentinel.UI

Button {
    id: root

    property string variant: "secondary" // "primary" | "secondary" | "ghost" | "danger"
    property bool active: false
    property bool compact: false
    property bool monospace: false

    implicitHeight: compact ? 34 : Theme.touchTarget
    implicitWidth: Math.max(compact ? 72 : 96, labelItem.implicitWidth + (compact ? 24 : 32))
    padding: 0
    hoverEnabled: true

    readonly property color targetBg: {
        if (!root.enabled) {
            return variant === "ghost" ? "transparent" : Theme.surfaceSubtle
        }
        if (variant === "primary") {
            if (root.down) return Theme.accentHover
            if (root.hovered) return Theme.accentHover
            return Theme.accentPrimary
        }
        if (variant === "danger") {
            if (root.down || root.hovered) return Theme.statusDangerBg
            return Theme.surface
        }
        if (variant === "ghost") {
            if (root.active || root.down || root.hovered) return Theme.surfaceHover
            return "transparent"
        }
        if (root.active) {
            return Theme.surfaceSubtle
        }
        if (root.down || root.hovered) {
            return Theme.surfaceHover
        }
        return Theme.surface
    }

    readonly property color targetBorder: {
        if (!root.enabled) {
            return variant === "ghost" ? "transparent" : Theme.borderSubtle
        }
        if (variant === "primary") {
            return root.hovered || root.down ? Theme.accentHover : Theme.accentPrimary
        }
        if (variant === "danger") {
            return Theme.statusDangerBorder
        }
        if (variant === "ghost") {
            return root.active ? Theme.borderSubtle : "transparent"
        }
        if (root.active || root.activeFocus) {
            return Theme.accentPrimary
        }
        return Theme.borderStrong
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.targetBg
        border.width: root.variant === "ghost" && !root.active ? 0 : 1
        border.color: root.targetBorder

        Behavior on color {
            ColorAnimation { duration: Theme.motionFast }
        }
        Behavior on border.color {
            ColorAnimation { duration: Theme.motionFast }
        }
    }

    contentItem: Label {
        id: labelItem
        text: root.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        font.family: root.monospace ? Theme.fontMono : Theme.fontSans
        font.pixelSize: root.compact ? Theme.textTable : Theme.textBase
        font.weight: (root.variant === "primary" || root.active || root.variant === "danger") ? Font.DemiBold : Font.Medium
        color: {
            if (!root.enabled) {
                return Theme.inkMuted
            }
            if (root.variant === "primary") {
                return Theme.accentFg
            }
            if (root.variant === "danger") {
                return Theme.statusDanger
            }
            if (root.active) {
                return Theme.accentPrimary
            }
            if (root.variant === "ghost" && !root.hovered) {
                return Theme.inkSecondary
            }
            return Theme.inkPrimary
        }
    }
}
