import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 760
    minimumWidth: 720
    minimumHeight: 540
    visible: true
    title: qsTr("Omachat")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color surface: theme.colors.lighter_background || theme.background
    readonly property color surfaceRaised: theme.colors.selection || theme.background
    readonly property color muted: theme.colors.muted || theme.foreground
    readonly property color border: theme.colors.selection || theme.accent
    readonly property int controlRadius: Math.min(10, Math.max(4, theme.radius))
    readonly property int panelRadius: Math.min(16, Math.max(6, theme.radius))

    Shortcut { sequence: "Ctrl+Return"; enabled: !backend.busy; onActivated: send() }
    Shortcut { sequence: "Ctrl+L"; onActivated: projectField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+E"; enabled: !backend.busy; onActivated: backend.canEdit = !backend.canEdit }
    Shortcut { sequence: "Ctrl+N"; enabled: !backend.busy; onActivated: backend.clearConversation() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }

    function send() {
        if (messageField.text.trim() === "")
            return
        backend.sendMessage(messageField.text)
        messageField.clear()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Label {
                        text: qsTr("Omachat")
                        font.pixelSize: 23
                        font.bold: true
                    }
                    Label {
                        text: qsTr("Your Omarchy coding companion")
                        color: win.muted
                        font.pixelSize: 12
                        font.weight: Font.Normal
                    }
                }

                Rectangle {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: agentLabel.implicitWidth + 30
                    radius: 17
                    color: win.surface
                    border.color: win.border

                    Row {
                        anchors.centerIn: parent
                        spacing: 8

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 7
                            height: 7
                            radius: 4
                            color: backend.agentAvailable ? theme.accent : win.muted
                        }
                        Label {
                            id: agentLabel
                            text: backend.agent !== "" ? qsTr("%1 connected").arg(backend.agent) : qsTr("No agent")
                            color: win.muted
                            font.pixelSize: 12
                            font.weight: Font.Normal
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: clearLabel.implicitWidth + 24
                    Layout.preferredHeight: 32
                    radius: 9
                    color: clearMouse.containsMouse ? win.surfaceRaised : "transparent"
                    border.color: clearMouse.containsMouse ? win.border : "transparent"
                    Label {
                        id: clearLabel
                        anchors.centerIn: parent
                        text: qsTr("Clear")
                        color: win.muted
                        font.pixelSize: 12
                        font.weight: Font.Normal
                    }
                    MouseArea {
                        id: clearMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !backend.busy
                        onClicked: backend.clearConversation()
                    }
                    ToolTip.visible: clearMouse.containsMouse
                    ToolTip.text: qsTr("Clear conversation")
                    ToolTip.delay: 500
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                radius: win.controlRadius
                color: win.surface
                border.color: projectField.activeFocus ? theme.accent : win.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    spacing: 10

                    Label {
                        Layout.preferredWidth: 76
                        text: qsTr("Workspace")
                        color: win.muted
                        font.pixelSize: 11
                        font.weight: Font.Normal
                    }
                    TextField {
                        id: projectField
                        Layout.fillWidth: true
                        implicitHeight: 34
                        text: backend.projectPath
                        placeholderText: ""
                        selectByMouse: true
                        color: theme.foreground
                        font.pixelSize: 13
                        font.weight: Font.Normal
                        background: Item {}
                        onAccepted: backend.projectPath = text
                        onEditingFinished: backend.projectPath = text
                    }
                    Rectangle {
                        Layout.preferredWidth: editLabel.implicitWidth + 22
                        Layout.preferredHeight: 30
                        radius: 9
                        color: backend.canEdit ? theme.accent : editMouse.containsMouse ? win.surfaceRaised : "transparent"
                        border.color: backend.canEdit ? "transparent" : win.border
                        Label {
                            id: editLabel
                            anchors.centerIn: parent
                            text: backend.canEdit ? qsTr("Can edit files") : qsTr("Read-only")
                            color: backend.canEdit ? theme.accentForeground : win.muted
                            font.pixelSize: 12
                            font.weight: Font.Normal
                        }
                        MouseArea {
                            id: editMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy
                            onClicked: backend.canEdit = !backend.canEdit
                        }
                        ToolTip.visible: editMouse.containsMouse
                        ToolTip.text: qsTr("Let the agent change files in the workspace")
                        ToolTip.delay: 500
                    }
                    Rectangle {
                        Layout.preferredWidth: useFolderLabel.implicitWidth + 22
                        Layout.preferredHeight: 30
                        radius: 9
                        color: useFolderMouse.containsMouse ? win.surfaceRaised : "transparent"
                        border.color: win.border
                        Label {
                            id: useFolderLabel
                            anchors.centerIn: parent
                            text: qsTr("Use folder")
                            color: win.muted
                            font.pixelSize: 12
                            font.weight: Font.Normal
                        }
                        MouseArea {
                            id: useFolderMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy
                            onClicked: backend.projectPath = projectField.text
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: win.panelRadius
                color: win.surface
                border.color: win.border

                Item {
                    anchors.fill: parent
                    anchors.margins: 20

                    ListView {
                        id: transcript
                        anchors.fill: parent
                        clip: true
                        spacing: 14
                        model: backend.messages
                        delegate: Item {
                            id: messageDelegate
                            required property string role
                            required property string text
                            width: transcript.width
                            height: bubble.height

                            Rectangle {
                                id: bubble
                                width: Math.min(messageDelegate.width * 0.82, 760)
                                height: bubbleText.implicitHeight + 25
                                x: messageDelegate.role === "user" ? messageDelegate.width - width : 0
                                radius: win.controlRadius
                                color: messageDelegate.role === "user" ? theme.accent : messageDelegate.role === "error" ? win.surfaceRaised : theme.background
                                border.color: messageDelegate.role === "user" ? "transparent" : messageDelegate.role === "error" ? theme.colors.red || theme.accent : win.border

                                Label {
                                    id: bubbleText
                                    anchors.fill: parent
                                    anchors.margins: 13
                                    text: messageDelegate.text
                                    wrapMode: Text.Wrap
                                    color: messageDelegate.role === "user" ? theme.accentForeground : messageDelegate.role === "error" ? theme.colors.red || theme.accent : messageDelegate.role === "activity" ? win.muted : theme.foreground
                                    textFormat: Text.PlainText
                                    lineHeight: 1.15
                                    font.weight: Font.Normal
                                    font.italic: messageDelegate.role === "activity"
                                }
                            }
                        }
                        onCountChanged: if (count > 0) positionViewAtEnd()

                        Column {
                            anchors.centerIn: parent
                            spacing: 12
                            visible: transcript.count === 0

                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("What are we building?")
                                font.pixelSize: 20
                                font.bold: true
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("Ask for an idea, a plan, or a first implementation.")
                                color: win.muted
                                font.pixelSize: 13
                                font.weight: Font.Normal
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("Omachat is ready in %1").arg(backend.projectPath)
                                color: win.muted
                                font.pixelSize: 11
                                font.weight: Font.Normal
                                elide: Text.ElideMiddle
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                radius: win.panelRadius
                color: win.surface
                border.color: messageField.activeFocus ? theme.accent : win.border

                TextArea {
                    id: messageField
                    anchors.left: parent.left
                    anchors.right: sendButton.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: 6
                    anchors.rightMargin: 12
                    placeholderText: qsTr("Describe what you want to build…")
                    wrapMode: TextEdit.Wrap
                    enabled: !backend.busy && backend.agentAvailable
                    selectByMouse: true
                    color: theme.foreground
                    placeholderTextColor: win.muted
                    font.pixelSize: 14
                    font.weight: Font.Normal
                    background: Item {}
                    padding: 6
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & Qt.ControlModifier) {
                            send()
                            event.accepted = true
                        }
                    }
                }

                Rectangle {
                    id: sendButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.rightMargin: 10
                    width: sendContent.implicitWidth + 28
                    height: 36
                    radius: 10
                    color: sendMouse.enabled ? theme.accent : win.surfaceRaised
                    opacity: sendMouse.enabled ? 1 : 0.6

                    Label {
                        id: sendContent
                        anchors.centerIn: parent
                        text: backend.busy ? qsTr("Working…") : qsTr("Send")
                        color: sendMouse.enabled ? theme.accentForeground : win.muted
                        font.bold: true
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: sendMouse
                        anchors.fill: parent
                        enabled: !backend.busy && backend.agentAvailable && messageField.text.trim() !== ""
                        onClicked: send()
                    }
                }

            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    text: backend.status
                    color: win.muted
                    font.pixelSize: 11
                    font.weight: Font.Normal
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("Ctrl+Return to send")
                    color: win.muted
                    font.pixelSize: 11
                    font.weight: Font.Normal
                }
                Label {
                    text: qsTr("F1 for shortcuts")
                    color: win.muted
                    font.pixelSize: 11
                    font.weight: Font.Normal
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: win.border
            radius: win.panelRadius
        }
        ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 10
            Label { text: qsTr("Keyboard shortcuts"); font.bold: true; font.pixelSize: 20 }
            Label { text: qsTr("Ctrl+Return  Send message"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+L  Focus project folder"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+E  Allow or block file edits"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+N  Clear conversation"); font.weight: Font.Normal }
            Label { text: qsTr("F1 or Ctrl+?  Show this help"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+Q  Quit"); font.weight: Font.Normal }
        }
    }
}
