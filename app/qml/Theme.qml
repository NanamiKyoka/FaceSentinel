pragma Singleton
import QtQuick

QtObject {
    id: theme

    property bool darkMode: false

    function toggleTheme() {
        darkMode = !darkMode
    }

    readonly property var _installedFonts: Qt.fontFamilies()

    function _pickFont(candidates, fallback) {
        const list = _installedFonts
        for (let i = 0; i < candidates.length; ++i) {
            if (list.indexOf(candidates[i]) !== -1) {
                return candidates[i]
            }
        }
        return fallback
    }

    readonly property string fontSans: _pickFont(
        ["Inter", "PingFang SC", "Hiragino Sans GB", "Microsoft YaHei UI", "Microsoft YaHei", "Noto Sans CJK SC", "WenQuanYi Micro Hei"],
        "sans-serif"
    )
    readonly property string fontMono: _pickFont(
        ["JetBrains Mono", "Geist Mono", "Cascadia Mono", "Consolas", "SFMono-Regular", "DejaVu Sans Mono", "Noto Sans Mono"],
        "monospace"
    )

    readonly property color canvas: darkMode ? "#141412" : "#F6F4EF"
    readonly property color surface: darkMode ? "#1C1B18" : "#FFFFFF"
    readonly property color surfaceSubtle: darkMode ? "#24231F" : "#EFECE5"
    readonly property color surfaceHeader: darkMode ? "#21201C" : "#F9F8F5"
    readonly property color surfaceRowHover: darkMode ? "#25241F" : "#FAF9F6"
    readonly property color surfaceHover: darkMode ? "#2C2B26" : "#EAE6DD"

    readonly property color borderSubtle: darkMode ? "#2E2D28" : "#E6E2D8"
    readonly property color borderStrong: darkMode ? "#45433C" : "#CFC9BC"

    readonly property color inkPrimary: darkMode ? "#F2F0E9" : "#181816"
    readonly property color inkSecondary: darkMode ? "#A6A298" : "#57554E"
    readonly property color inkMuted: darkMode ? "#706D65" : "#8C887E"

    readonly property color accentPrimary: darkMode ? "#2F9E7A" : "#165B46"
    readonly property color accentHover: darkMode ? "#3BB58D" : "#114736"
    readonly property color accentSoft: darkMode ? "#172E26" : "#E7F1ED"
    readonly property color accentFg: darkMode ? "#0E1A15" : "#FFFFFF"

    readonly property color statusSuccess: darkMode ? "#45B884" : "#1A7A52"
    readonly property color statusSuccessBg: darkMode ? "#162820" : "#E9F5EF"
    readonly property color statusSuccessBorder: darkMode ? Qt.rgba(69 / 255, 184 / 255, 132 / 255, 0.28) : Qt.rgba(26 / 255, 122 / 255, 82 / 255, 0.22)

    readonly property color statusWarning: darkMode ? "#E09B3D" : "#A6630B"
    readonly property color statusWarningBg: darkMode ? "#2A2115" : "#FDF3E3"
    readonly property color statusWarningBorder: darkMode ? Qt.rgba(224 / 255, 155 / 255, 61 / 255, 0.28) : Qt.rgba(166 / 255, 99 / 255, 11 / 255, 0.24)

    readonly property color statusDanger: darkMode ? "#E6685C" : "#BD3528"
    readonly property color statusDangerBg: darkMode ? "#2C1816" : "#FDECEB"
    readonly property color statusDangerBorder: darkMode ? Qt.rgba(230 / 255, 104 / 255, 92 / 255, 0.30) : Qt.rgba(189 / 255, 53 / 255, 40 / 255, 0.24)

    readonly property color statusInfo: darkMode ? "#629FCA" : "#295C82"
    readonly property color statusInfoBg: darkMode ? "#17242E" : "#EAF2F8"
    readonly property color statusInfoBorder: darkMode ? Qt.rgba(98 / 255, 159 / 255, 202 / 255, 0.28) : Qt.rgba(41 / 255, 92 / 255, 130 / 255, 0.22)

    readonly property color backdropInk: darkMode ? Qt.rgba(12 / 255, 12 / 255, 10 / 255, 0.48) : Qt.rgba(24 / 255, 24 / 255, 22 / 255, 0.16)
    readonly property color cameraWell: "#1C1B18"
    readonly property color standbyCanvas: "#141412"

    readonly property int textDisplay: 24
    readonly property int textTitle: 18
    readonly property int textSection: 15
    readonly property int textBase: 14
    readonly property int textTable: 13
    readonly property int textMeta: 12

    readonly property int radiusNone: 0
    readonly property int radiusSm: 4
    readonly property int radiusMd: 6
    readonly property int radiusLg: 8

    readonly property int spaceXs: 4
    readonly property int spaceSm: 8
    readonly property int spaceMd: 16
    readonly property int spaceLg: 24

    readonly property int sidebarExpanded: 224
    readonly property int sidebarCollapsed: 56
    readonly property int topbarHeight: 48
    readonly property int drawerWidth: 520
    readonly property int tableHeaderHeight: 38
    readonly property int rowHeight: 44
    readonly property int rowCompact: 36
    readonly property int touchTarget: 44

    readonly property int motionFast: 120
    readonly property int motionStandard: 180
}
