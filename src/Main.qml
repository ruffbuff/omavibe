import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 720
    minimumWidth: 560
    minimumHeight: 440
    visible: true
    title: qsTr("Omavibe")
    color: theme.background
    // Controls inherit this, so the whole window follows Omarchy's text size.
    font.pixelSize: theme.textSize
    font.family: theme.sansFamily
    font.weight: Font.Normal

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // Surfaces and borders are the background with a little of the text color
    // mixed in, as in Omarchy's own apps, so they suit every theme.
    readonly property color surface: theme.tint(theme.foreground, 0.04)
    readonly property color line: theme.tint(theme.foreground, 0.16)
    // Secondary and tertiary text are the foreground, softened, so they stay
    // readable on every theme (the palette's own "muted" is too faint on some).
    readonly property color secondary: Qt.alpha(theme.foreground, 0.72)
    readonly property color tertiary: Qt.alpha(theme.foreground, 0.55)
    readonly property color danger: theme.colors.red || theme.accent
    readonly property int small: theme.textSize - 1
    // Long answers are read, so the chat is a step larger than the controls.
    readonly property int chatSize: theme.textSize + 1
    // The transcript and composer share one readable column.
    readonly property int columnWidth: 820
    // 0 is the chat, 1 the settings.
    property int page: 0
    // Follow new text only while the reader is at the bottom.
    property bool following: true

    Shortcut { sequence: "Ctrl+,"; onActivated: win.page = win.page === 0 ? 1 : 0 }
    Shortcut { sequence: "Ctrl+L"; onActivated: { win.page = 1; settings.focusFolder() } }
    Shortcut { sequence: "Ctrl+E"; enabled: !backend.busy; onActivated: backend.canEdit = !backend.canEdit }
    Shortcut { sequence: "Ctrl+M"; enabled: win.page === 0 && !backend.busy; onActivated: modelPicker.open() }
    Shortcut { sequence: "Ctrl+N"; enabled: !backend.busy; onActivated: backend.clearConversation() }
    Shortcut { sequence: "Ctrl+Return"; enabled: win.page === 0 && backend.artifact.label !== undefined && !backend.busy
               onActivated: backend.launchArtifact() }
    // Esc leaves the settings first, then stops a running answer.
    Shortcut { sequence: "Escape"; enabled: win.page === 1; onActivated: win.page = 0 }
    Shortcut { sequence: "Escape"; enabled: win.page === 0 && backend.busy; onActivated: backend.stop() }
    // One key each: `omarchy agent look --keys` matches a single `sequence`.
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+W"; onActivated: Qt.quit() }

    function send() {
        if (messageField.text.trim() === "" || backend.busy || !backend.agentAvailable)
            return
        following = true
        backend.sendMessage(messageField.text)
        messageField.clear()
    }


    // How long the current answer has been running, so a long task shows it is
    // alive and not stuck.
    property int seconds: 0
    Timer {
        interval: 1000
        repeat: true
        running: backend.busy
        onRunningChanged: if (running) win.seconds = 0
        onTriggered: win.seconds++
    }
    function clock(total) {
        const m = Math.floor(total / 60), s = total % 60
        return m + ":" + (s < 10 ? "0" : "") + s
    }

    // The ASCII picture behind the chat. It is drawn in code, so it costs
    // nothing to start, and it moves only while the window is in front: always,
    // or just while the agent works, as chosen in the settings.
    Loader {
        anchors.fill: parent
        active: backgrounds.current !== ""
        sourceComponent: BackgroundAscii {
            scene: backgrounds.current
            running: win.active && (backgrounds.always || backend.busy)
            // More of the window's color when there is something to read.
            veilCenter: transcript.count > 0 || win.page === 1 ? 0.92 : 0.68
            veilEdge: transcript.count > 0 || win.page === 1 ? 0.75 : 0.15
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        StackLayout {
            anchors.fill: parent
            anchors.margins: 16
            currentIndex: win.page

            ColumnLayout {
                spacing: 12

                // Only the way to the settings; everything else is in the composer.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    Item { Layout.fillWidth: true }
                    IconButton {
                        id: gearButton
                        objectName: "gearButton"
                        Accessible.name: qsTr("Settings")
                        onClicked: win.page = 1
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Settings (Ctrl+,)")
                        ToolTip.delay: 600
                        color: win.secondary
                        rows: ["....###....",
                               ".##.###.##.",
                               ".#########.",
                               "..###.###..",
                               "####...####",
                               "###.....###",
                               "####...####",
                               "..###.###..",
                               ".#########.",
                               ".##.###.##.",
                               "....###...."]
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: transcript
                        objectName: "transcript"
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(parent.width, win.columnWidth)
                        clip: true
                        spacing: 0
                        topMargin: 8
                        bottomMargin: 8
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.messages
                        ScrollBar.vertical: ScrollBar {}
                        onMovementEnded: win.following = atYEnd
                        // Text grows as the agent writes: stay with it while the
                        // reader is at the bottom.
                        onContentHeightChanged: if (win.following) positionViewAtEnd()
                        onHeightChanged: if (win.following) positionViewAtEnd()

                        // While the agent works: a spinner, what it is doing,
                        // and for how long.
                        footer: Column {
                            width: transcript.width
                            // The answer as it is written.
                            AnswerView {
                                visible: backend.liveText !== ""
                                width: parent.width
                                text: backend.liveText
                                pixelSize: win.chatSize
                            }
                            Item {
                                width: transcript.width
                                height: backend.busy ? 34 : 0
                                visible: backend.busy
                                Row {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.verticalCenterOffset: 4
                                    spacing: 8
                                    BusyIndicator {
                                        running: backend.busy
                                        width: 22
                                        height: 22
                                        padding: 2
                                    }
                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Math.min(implicitWidth, transcript.width - 90)
                                        text: backend.activity
                                        color: win.secondary
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: win.clock(win.seconds)
                                        color: win.tertiary
                                        font.pixelSize: win.small
                                    }
                                }
                            }
                        }

                        delegate: Item {
                            id: row
                            required property int index
                            required property string role
                            required property string text
                            readonly property bool mine: role === "user"
                            readonly property bool step: role === "step"
                            // The step being done now is shown by the spinner
                            // row below, not twice.
                            readonly property bool current: step && backend.busy && index === transcript.count - 1
                            width: transcript.width
                            // Messages are far apart; the steps between them are close.
                            height: current ? 0 : (mine ? bubble.height : content.height) + (step ? 6 : 20)
                            visible: !current

                            // Your messages sit in an accent bubble on the far
                            // side; the agent's answer is plain text on the window.
                            Rectangle {
                                id: bubble
                                visible: row.mine
                                width: Math.min(row.width * 0.85, userText.implicitWidth + 28)
                                height: userText.implicitHeight + 20
                                x: row.width - width
                                radius: theme.radius
                                color: theme.accent
                                TextEdit {
                                    id: userText
                                    anchors.centerIn: parent
                                    width: parent.width - 28
                                    text: row.text
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.Wrap
                                    textFormat: TextEdit.PlainText
                                    color: theme.accentForeground
                                    selectionColor: theme.accentForeground
                                    selectedTextColor: theme.accent
                                    font.pixelSize: win.chatSize
                                }
                            }

                            Column {
                                id: content
                                visible: !row.mine
                                width: parent.width

                                // What the agent did: one quiet line each.
                                Label {
                                    visible: row.step
                                    width: parent.width
                                    text: row.text
                                    color: win.tertiary
                                    font.pixelSize: win.small
                                    elide: Text.ElideMiddle
                                }

                                // The answer: prose and code blocks in order.
                                AnswerView {
                                    visible: row.role === "assistant"
                                    width: parent.width
                                    text: row.role === "assistant" ? row.text : ""
                                    pixelSize: win.chatSize
                                }

                                // A screenshot the agent took of what it built.
                                Item {
                                    visible: row.role === "image"
                                    width: parent.width
                                    height: row.role === "image" ? shot.height + 2 : 0
                                    Rectangle {
                                        width: shot.width + 2
                                        height: shot.height + 2
                                        radius: Math.min(4, theme.radius)
                                        color: "transparent"
                                        border.color: theme.tint(theme.foreground, 0.2)
                                        Image {
                                            id: shot
                                            x: 1
                                            y: 1
                                            width: Math.min(content.width - 2, 560)
                                            height: implicitWidth > 0 ? width * implicitHeight / implicitWidth : 0
                                            source: row.role === "image" ? "file://" + row.text : ""
                                            sourceSize.width: 1120
                                            fillMode: Image.PreserveAspectFit
                                            asynchronous: true
                                        }
                                        TapHandler { onTapped: Qt.openUrlExternally("file://" + row.text) }
                                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                                    }
                                }

                                // An error is marked by a bar, not only by color.
                                Row {
                                    visible: row.role === "error"
                                    width: parent.width
                                    spacing: 10
                                    Rectangle {
                                        width: 3
                                        height: errorText.height
                                        radius: 1
                                        color: win.danger
                                    }
                                    MessageText {
                                        id: errorText
                                        width: parent.width - 13
                                        text: row.role === "error" ? row.text : ""
                                        markdownText: false
                                        color: win.danger
                                        pixelSize: win.chatSize
                                    }
                                }
                            }
                        }
                    }

                    // The empty state: one question and three ways to start.
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 32, 420)
                        spacing: 6
                        visible: transcript.count === 0

                        Label {
                            Layout.fillWidth: true
                            Layout.bottomMargin: 10
                            text: qsTr("What are we building?")
                            // The hero line of omarchy.org: monospace, tight.
                            font.family: theme.monoFamily
                            font.pixelSize: theme.textSize * 2
                            font.weight: Font.Medium
                            font.letterSpacing: -0.5
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                        }
                        Repeater {
                            model: [qsTr("Make a new Omarchy app"), qsTr("Make an Omarchy web app"),
                                    qsTr("Review this project")]
                            delegate: ActionButton {
                                required property string modelData
                                Layout.fillWidth: true
                                text: modelData
                                enabled: backend.agentAvailable
                                onClicked: { messageField.text = modelData; messageField.forceActiveFocus() }
                            }
                        }

                        // Earlier conversations, the newest few.
                        Label {
                            visible: backend.sessions.length > 0
                            Layout.topMargin: 18
                            Layout.leftMargin: 6
                            text: qsTr("Recent")
                            leftPadding: 4
                            rightPadding: 4
                            background: Rectangle { color: Qt.alpha(theme.background, 0.88) }
                            font.family: theme.monoFamily
                            font.weight: Font.DemiBold
                            font.pixelSize: win.small
                            color: win.tertiary
                        }
                        Repeater {
                            model: backend.sessions.slice(0, 4)
                            delegate: SessionRow {
                                required property var modelData
                                Layout.fillWidth: true
                                title: modelData.title
                                updated: modelData.updated
                                onOpened: backend.openSession(modelData.id)
                                onRemoved: backend.deleteSession(modelData.id)
                            }
                        }
                    }
                }

                // What the agent just built, and the way to start it.
                Rectangle {
                    id: artifactBar
                    objectName: "artifactBar"
                    visible: backend.artifact.label !== undefined && !backend.busy
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    Layout.maximumWidth: win.columnWidth
                    Layout.preferredHeight: 48
                    radius: theme.radius
                    color: win.surface
                    border.color: win.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 8
                        spacing: 8
                        Label {
                            Layout.fillWidth: true
                            text: backend.artifact.title !== undefined ? backend.artifact.title : ""
                            font.family: theme.monoFamily
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        ActionButton {
                            text: qsTr("Show folder")
                            onClicked: backend.showArtifactFolder()
                        }
                        ActionButton {
                            objectName: "launchButton"
                            primary: true
                            text: backend.artifact.label !== undefined ? backend.artifact.label : ""
                            onClicked: backend.launchArtifact()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Ctrl+Enter")
                            ToolTip.delay: 600
                        }
                    }
                }

                // The composer, one row: what to build, then what the agent may do,
                // which model it is, and the send button. It grows upward with a
                // longer message.
                Rectangle {
                    id: composer
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    Layout.maximumWidth: win.columnWidth
                    Layout.preferredHeight: composerColumn.implicitHeight + 16
                    radius: theme.radius
                    color: win.surface
                    border.color: messageField.activeFocus ? theme.accent : win.line

                    // On one line everything shares a centre; a longer message grows
                    // upward and the controls stay at the bottom edge.
                    readonly property bool multiline: messageField.contentHeight > win.chatSize * 2.2
                    RowLayout {
                        id: composerColumn
                        anchors.fill: parent
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 6

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.alignment: composer.multiline ? Qt.AlignBottom : Qt.AlignVCenter
                            Layout.preferredHeight: Math.max(28, Math.min(messageField.contentHeight + 8, theme.textSize * 9))
                            clip: true

                            TextArea {
                                id: messageField
                                objectName: "messageField"
                                // No placeholderText: Material's floats it above typed
                                // text. The hint below is ours and hides when typing.
                                wrapMode: TextEdit.Wrap
                                enabled: backend.agentAvailable
                                selectByMouse: true
                                color: theme.foreground
                                background: Item {}
                                padding: 4
                                leftPadding: 2
                                verticalAlignment: TextEdit.AlignVCenter
                                font.pixelSize: win.chatSize
                                Accessible.name: qsTr("Describe what you want to build…")
                                Component.onCompleted: forceActiveFocus()
                                Label {
                                    visible: messageField.text.length === 0 && messageField.preeditText.length === 0
                                    x: messageField.leftPadding
                                    y: (messageField.height - height) / 2
                                    width: messageField.width - messageField.leftPadding - messageField.rightPadding
                                    text: backend.agentAvailable ? qsTr("Describe what you want to build…") : backend.status
                                    color: win.secondary
                                    font.pixelSize: win.chatSize
                                    elide: Text.ElideRight
                                }
                                // Enter sends; Shift+Enter starts a new line.
                                Keys.onReturnPressed: event => {
                                    if (event.modifiers & Qt.ShiftModifier) {
                                        event.accepted = false
                                    } else {
                                        win.send()
                                        event.accepted = true
                                    }
                                }
                            }
                        }


                        Chip {
                            Layout.alignment: composer.multiline ? Qt.AlignBottom : Qt.AlignVCenter
                            id: editChip
                            objectName: "editChip"
                            text: qsTr("Can edit files")
                            dot: true
                            active: backend.canEdit
                            enabled: !backend.busy
                            onClicked: backend.canEdit = !backend.canEdit
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Let the agent change files in the workspace (Ctrl+E)")
                            ToolTip.delay: 600
                        }
                        ModelPicker {
                            Layout.alignment: composer.multiline ? Qt.AlignBottom : Qt.AlignVCenter
                            id: modelPicker
                            secondary: win.secondary
                            tertiary: win.tertiary
                        }
                        QuietButton {
                            Layout.alignment: composer.multiline ? Qt.AlignBottom : Qt.AlignVCenter
                            visible: transcript.count > 0
                            text: qsTr("Clear")
                            implicitHeight: 28
                            enabled: !backend.busy
                            onClicked: backend.clearConversation()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Clear conversation (Ctrl+N)")
                            ToolTip.delay: 600
                        }
                        ActionButton {
                            Layout.alignment: composer.multiline ? Qt.AlignBottom : Qt.AlignVCenter
                            id: sendButton
                            objectName: "sendButton"
                            primary: true
                            controlHeight: 28
                            enabled: backend.busy || (backend.agentAvailable && messageField.text.trim() !== "")
                            text: backend.busy ? qsTr("Stop") : qsTr("Send")
                            onClicked: backend.busy ? backend.stop() : win.send()
                        }
                    }
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    Layout.maximumWidth: win.columnWidth
                    spacing: 12

                    Rectangle {
                        id: statusDot
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: backend.busy ? theme.accent : backend.agentAvailable ? theme.colors.green || theme.accent : win.tertiary
                        SequentialAnimation on opacity {
                            running: backend.busy
                            loops: Animation.Infinite
                            NumberAnimation { to: 0.25; duration: 600 }
                            NumberAnimation { to: 1; duration: 600 }
                            onRunningChanged: if (!running) statusDot.opacity = 1
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: backend.status
                        color: win.secondary
                        font.pixelSize: win.small
                        elide: Text.ElideRight
                    }
                    // Where the agent works; a click changes it in the settings.
                    Label {
                        objectName: "workspaceLabel"
                        Layout.maximumWidth: 260
                        text: backend.projectPath.replace(/^\/home\/[^/]+/, "~")
                        color: workspaceHover.hovered ? theme.foreground : win.tertiary
                        font.pixelSize: win.small
                        elide: Text.ElideMiddle
                        HoverHandler { id: workspaceHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: { win.page = 1; settings.focusFolder() } }
                    }
                    Label {
                        text: qsTr("F1 for shortcuts")
                        color: win.tertiary
                        font.pixelSize: win.small
                    }
                }
            }

            SettingsPage {
                id: settings
                secondary: win.secondary
                tertiary: win.tertiary
                onBack: win.page = 0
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
            border.color: win.line
            radius: theme.radius
        }
        ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 8
            Label { text: qsTr("Keyboard shortcuts"); font.family: theme.monoFamily; font.weight: Font.DemiBold; font.letterSpacing: -0.3; font.pixelSize: theme.textSize * 1.6; Layout.bottomMargin: 6 }
            Label { text: qsTr("Enter  Send message"); font.weight: Font.Normal }
            Label { text: qsTr("Shift+Enter  New line"); font.weight: Font.Normal }
            Label { text: qsTr("Esc  Stop the answer"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+Enter  Run what was built"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+,  Settings"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+L  Change the workspace"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+E  Allow or block file edits"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+M  Choose the model"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+N  Clear conversation"); font.weight: Font.Normal }
            Label { text: qsTr("F1 or Ctrl+?  Show this help"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+Q  Quit"); font.weight: Font.Normal }
        }
    }
}
