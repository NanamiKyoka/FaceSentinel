pragma Singleton
import QtQuick

QtObject {
    readonly property color bgPrimary: "#0b1017"
    readonly property color bgSurface: "#121923"
    readonly property color bgElevated: "#182230"
    readonly property color border: "#263345"

    readonly property color accent: "#38bdf8"
    readonly property color accentMuted: "#1e3a52"
    readonly property color success: "#22c55e"
    readonly property color warning: "#f59e0b"
    readonly property color danger: "#ef4444"

    readonly property color textPrimary: "#f1f5f9"
    readonly property color textSecondary: "#94a3b8"
    readonly property color textMuted: "#64748b"

    readonly property int radiusSm: 6
    readonly property int radiusMd: 10
    readonly property int radiusLg: 14
    readonly property int spaceSm: 8
    readonly property int spaceMd: 16
    readonly property int spaceLg: 24
}
