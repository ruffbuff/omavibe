import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where the agent works and what it may do: set once, so not on the chat.
Item {
    id: page
    property color secondary: theme.foreground
    property color tertiary: theme.foreground
    signal back()

    function focusFolder() { folderField.forceActiveFocus(); folderField.selectAll() }

    ColumnLayout {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 32, 640)
        anchors.topMargin: 8
        spacing: 24

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Settings")
                font.pixelSize: theme.textSize * 1.8
                font.bold: true
            }
            ActionButton {
                text: qsTr("Back to chat")
                onClicked: page.back()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Workspace"); font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("The folder the agent works in. A new app or web app is created inside it.")
                color: page.secondary
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextField {
                    id: folderField
                    objectName: "projectField"
                    Layout.fillWidth: true
                    text: backend.projectPath
                    selectByMouse: true
                    Accessible.name: qsTr("Workspace")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 8
                    bottomPadding: 8
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: theme.tint(theme.foreground, 0.04)
                        border.color: folderField.activeFocus ? theme.accent : theme.tint(theme.foreground, 0.2)
                    }
                    onAccepted: backend.projectPath = text
                    onEditingFinished: backend.projectPath = text
                }
                ActionButton {
                    text: qsTr("Choose folder…")
                    enabled: !backend.busy
                    onClicked: backend.chooseFolder()
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.tint(theme.foreground, 0.1) }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: backgrounds.entries.length > 0
            Label { text: qsTr("Background"); font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("A looping ASCII picture behind the chat. With Keep moving off, it moves only while the agent works.")
                color: page.secondary
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Chip {
                    objectName: "backgroundOff"
                    text: qsTr("None")
                    active: backgrounds.current === ""
                    onClicked: backgrounds.current = ""
                }
                Repeater {
                    model: backgrounds.entries
                    delegate: Chip {
                        required property var modelData
                        text: modelData.name
                        active: backgrounds.current === modelData.id
                        onClicked: backgrounds.current = modelData.id
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 6
                Chip {
                    text: qsTr("Keep moving")
                    dot: true
                    active: backgrounds.always
                    enabled: backgrounds.current !== ""
                    onClicked: backgrounds.always = !backgrounds.always
                }
                Chip {
                    text: qsTr("Match theme colors")
                    dot: true
                    active: backgrounds.matchTheme
                    enabled: backgrounds.current !== ""
                    onClicked: backgrounds.matchTheme = !backgrounds.matchTheme
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.tint(theme.foreground, 0.1) }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Permissions"); font.bold: true }
            Chip {
                id: editChip
                objectName: "editSwitch"
                text: qsTr("Can edit files")
                dot: true
                active: backend.canEdit
                enabled: !backend.busy
                onClicked: backend.canEdit = !backend.canEdit
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Off, the agent only reads and answers. On, it writes files in the workspace and runs build commands: scaffolding, cmake, tests, git.")
                color: page.secondary
                wrapMode: Text.Wrap
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.tint(theme.foreground, 0.1) }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Agent"); font.bold: true }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    text: backend.agentAvailable ? qsTr("%1 connected").arg(backend.agent) : backend.status
                    color: page.secondary
                    wrapMode: Text.Wrap
                }
                ActionButton {
                    text: qsTr("Check again")
                    onClicked: backend.refreshAgent()
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Omachat uses the agent chosen in the Omarchy Agents panel.")
                color: page.tertiary
                wrapMode: Text.Wrap
            }
        }
    }
}
