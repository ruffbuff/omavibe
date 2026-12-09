import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1040
    height: 720
    minimumWidth: 680
    minimumHeight: 500
    visible: true
    title: qsTr("Omachat")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    Shortcut { sequence: "Ctrl+Return"; enabled: !backend.busy; onActivated: send() }
    Shortcut { sequence: "Ctrl+L"; onActivated: projectField.forceActiveFocus() }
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
            anchors.margins: 24
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Label {
                    text: qsTr("Omachat")
                    font.pixelSize: 28
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    text: backend.agent !== "" ? qsTr("Using %1").arg(backend.agent) : qsTr("No agent selected")
                    color: theme.colors.muted || theme.foreground
                    elide: Text.ElideRight
                }
                Button {
                    text: qsTr("Clear")
                    enabled: !backend.busy
                    onClicked: backend.clearConversation()
                    Material.roundedScale: theme.radius
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label { text: qsTr("Project") }
                TextField {
                    id: projectField
                    Layout.fillWidth: true
                    text: backend.projectPath
                    placeholderText: qsTr("Project folder")
                    selectByMouse: true
                    onAccepted: backend.projectPath = text
                    onEditingFinished: backend.projectPath = text
                    Material.roundedScale: theme.radius
                }
                Button {
                    text: qsTr("Use folder")
                    enabled: !backend.busy
                    onClicked: backend.projectPath = projectField.text
                    Material.roundedScale: theme.radius
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.colors.lighter_background || theme.background
                radius: theme.radius
                border.color: theme.colors.selection || theme.accent

                ListView {
                    id: transcript
                    anchors.fill: parent
                    anchors.margins: 16
                    clip: true
                    spacing: 12
                    model: backend.messages
                    delegate: Rectangle {
                        id: messageDelegate
                        required property string role
                        required property string text
                        width: transcript.width
                        implicitHeight: body.implicitHeight + 24
                        radius: Math.min(8, theme.radius)
                        color: role === "user" ? theme.colors.selection || theme.accent : theme.background
                        border.color: role === "user" ? "transparent" : theme.colors.selection || theme.accent

                        Label {
                            id: body
                            anchors.fill: parent
                            anchors.margins: 12
                            text: messageDelegate.text
                            wrapMode: Text.Wrap
                            color: role === "user" ? theme.accentForeground : theme.foreground
                            textFormat: Text.PlainText
                        }
                    }
                    onCountChanged: if (count > 0) positionViewAtEnd()

                    Label {
                        anchors.centerIn: parent
                        visible: transcript.count === 0
                        text: qsTr("Ask Omachat how to build your Omarchy app")
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextArea {
                    id: messageField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 72
                    placeholderText: qsTr("Describe what you want to build…")
                    wrapMode: TextEdit.Wrap
                    enabled: !backend.busy && backend.agentAvailable
                    selectByMouse: true
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & Qt.ControlModifier) {
                            send()
                            event.accepted = true
                        }
                    }
                    Material.roundedScale: theme.radius
                }
                Button {
                    id: sendButton
                    text: backend.busy ? qsTr("Working…") : qsTr("Send")
                    highlighted: true
                    enabled: !backend.busy && backend.agentAvailable && messageField.text.trim() !== ""
                    onClicked: send()
                    Material.roundedScale: theme.radius
                    contentItem: Label {
                        text: sendButton.text
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: backend.status
                color: theme.colors.muted || theme.foreground
                elide: Text.ElideRight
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
            border.color: theme.colors.selection || theme.accent
            radius: theme.radius
        }
        ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 8
            Label { text: qsTr("Keyboard shortcuts"); font.bold: true; font.pixelSize: 20 }
            Label { text: qsTr("Ctrl+Return  Send message") }
            Label { text: qsTr("Ctrl+L  Focus project folder") }
            Label { text: qsTr("Ctrl+N  Clear conversation") }
            Label { text: qsTr("F1 or Ctrl+?  Show this help") }
            Label { text: qsTr("Ctrl+Q  Quit") }
        }
    }
}
