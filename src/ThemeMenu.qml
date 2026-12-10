import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The look of the desktop and of this window, from the corner of the window:
// the Omarchy theme (which changes everything, as the theme switcher does),
// the next wallpaper, and the ASCII picture behind the chat.
Item {
    id: root
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight
    // Set when the menu closes, so the press that closes it does not open it again.
    property double closedAt: 0

    function toggle() {
        if (popup.opened)
            popup.close()
        else if (Date.now() - closedAt > 250) {
            backend.refreshThemes()
            popup.open()
        }
    }

    IconButton {
        id: button
        objectName: "themeButton"
        rows: ["....#....", ".#.....#.", "...###...", "..#####..", "#.#####.#", "..#####..", "...###...", ".#.....#.", "....#...."]
        color: theme.tint(theme.foreground, 0.7)
        Accessible.name: qsTr("Theme and background")
        ToolTip.visible: hovered && !popup.opened
        ToolTip.text: qsTr("Theme and background")
        ToolTip.delay: 600
        onClicked: root.toggle()
    }

    Popup {
        id: popup
        objectName: "themeMenu"
        // Opens under the button, its right edge on the button's.
        // Positions are in the window's units, sizes in the overlay's.
        x: root.width - width / backend.zoom
        y: root.height + 4
        width: 260 * backend.zoom
        padding: 8
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: root.closedAt = Date.now()
        background: Rectangle {
            radius: theme.radius
            color: theme.background
            border.color: theme.tint(theme.foreground, 0.16)
        }

        contentItem: ScaledColumn {
            spacing: 6

            Label {
                text: qsTr("Theme")
                Layout.leftMargin: 6
                font.family: theme.monoFamily
                font.weight: Font.DemiBold
                font.pixelSize: theme.textSize - 1
                color: Qt.alpha(theme.foreground, 0.55)
            }
            ListView {
                id: themes
                objectName: "themeList"
                Layout.fillWidth: true
                // Short enough that the whole menu fits the window at any zoom.
                implicitHeight: Math.min(contentHeight, Math.max(84, root.Window.height / backend.zoom - 340))
                clip: true
                model: backend.themes
                ScrollBar.vertical: ScrollBar {}
                delegate: MenuRow {
                    required property string modelData
                    width: ListView.view.width
                    text: modelData
                    marked: modelData === backend.currentTheme
                    onChosen: backend.setTheme(modelData)
                }
                Label {
                    anchors.centerIn: parent
                    visible: themes.count === 0
                    text: qsTr("Omarchy's themes are not available")
                    color: Qt.alpha(theme.foreground, 0.55)
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.tint(theme.foreground, 0.1) }
            MenuRow {
                Layout.fillWidth: true
                text: qsTr("Next wallpaper")
                onChosen: backend.nextWallpaper()
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.tint(theme.foreground, 0.1) }

            Label {
                text: qsTr("Background")
                Layout.leftMargin: 6
                font.family: theme.monoFamily
                font.weight: Font.DemiBold
                font.pixelSize: theme.textSize - 1
                color: Qt.alpha(theme.foreground, 0.55)
            }
            MenuRow {
                Layout.fillWidth: true
                text: qsTr("None")
                marked: backgrounds.current === ""
                onChosen: backgrounds.current = ""
            }
            Repeater {
                model: backgrounds.entries
                delegate: MenuRow {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name
                    marked: backgrounds.current === modelData.id
                    onChosen: backgrounds.current = modelData.id
                }
            }
        }
    }
}
