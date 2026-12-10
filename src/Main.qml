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

    // The width the layout sees, which is the window's less the zoom.
    readonly property real logicalWidth: width / backend.zoom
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
    onPageChanged: pageFade.restart()
    // A panel with a narrow strip on its left: the sidebar's mark.
    readonly property var sidebarIcon: ["#########", "#.#.....#", "#.#.....#", "#.#.....#", "#.#.....#", "#########"]

    Shortcut { sequence: "Ctrl+,"; onActivated: win.page = win.page === 0 ? 1 : 0 }
    // Zoom as in Omarchy's other apps: Ctrl and the wheel (see main.cpp), Ctrl
    // with plus, minus and 0, or Super with plus and minus. F11 fills the screen.
    Shortcut { sequences: ["Ctrl+=", "Ctrl++", "Meta+=", "Meta++"]; onActivated: win.zoomed(1) }
    Shortcut { sequences: ["Ctrl+-", "Meta+-"]; onActivated: win.zoomed(-1) }
    Shortcut { sequences: ["Ctrl+0", "Meta+0"]; onActivated: { backend.resetZoom(); win.zoomed(0) } }
    Shortcut { sequence: "F11"; onActivated: win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    Shortcut { sequence: "Ctrl+T"; onActivated: themeMenu.toggle() }
    Shortcut { sequence: "Ctrl+B"; onActivated: backend.sidebarOpen = !backend.sidebarOpen }
    Shortcut { sequence: "Ctrl+L"; onActivated: { win.page = 1; settings.focusFolder() } }
    Shortcut { sequence: "Ctrl+E"; enabled: !backend.busy; onActivated: backend.canEdit = !backend.canEdit }
    Shortcut { sequence: "Ctrl+M"; enabled: win.page === 0 && !backend.busy; onActivated: modelPicker.open() }
    Shortcut { sequence: "Ctrl+N"; enabled: !backend.busy; onActivated: sidebar.newConversation() }
    Shortcut { sequence: "F2"; enabled: win.page === 0 && !messageField.activeFocus; onActivated: sidebar.renameCurrent() }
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

    function zoomed(steps) {
        if (steps !== 0)
            backend.zoomBy(steps)
        zoomNote.show()
    }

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
            veilCenter: transcript.count > 0 || win.page === 1 ? 0.92 : 0.82
            veilEdge: transcript.count > 0 || win.page === 1 ? 0.75 : 0.2
        }
    }

    // Everything but the background picture is laid out at 1/zoom of the
    // window's size and scaled up, so zooming changes size, not arrangement.
    Item {
        id: scaled
        width: win.width / backend.zoom
        height: win.height / backend.zoom
        scale: backend.zoom
        transformOrigin: Item.TopLeft
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        // A tap on bare window takes the keyboard off the field that has it.
        TapHandler {
            onTapped: point => {
                const held = win.activeFocusItem
                if (held && held.contains(held.mapFromItem(null, point.scenePosition)))
                    return
                win.contentItem.forceActiveFocus(Qt.MouseFocusReason)
            }
        }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // The sidebar slides in and out, and its edge is dragged to resize it.
            Item {
                id: sidebarHost
                Layout.fillHeight: true
                clip: true
                readonly property bool shown: backend.sidebarOpen && win.logicalWidth >= 640
                property bool dragging: false
                Layout.preferredWidth: shown ? backend.sidebarWidth : 0
                Behavior on Layout.preferredWidth {
                    enabled: !sidebarHost.dragging
                    NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                }
                opacity: shown ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 200 } }

                Sidebar {
                    id: sidebar
                    objectName: "sidebar"
                    // Always laid out at its full width, so it is revealed, not squeezed.
                    x: win.rightToLeft ? parent.width - width : 0
                    width: backend.sidebarWidth
                    height: parent.height
                    page: win.page
                    onNewConversation: { backend.clearConversation(); win.page = 0; messageField.forceActiveFocus() }
                    onConversationOpened: { win.page = 0; win.following = true; messageField.forceActiveFocus() }
                    onSettingsOpened: win.page = win.page === 1 ? 0 : 1
                    onHideRequested: backend.sidebarOpen = false
                }

                // The edge: wide enough to grab, a thin line when pointed at.
                Item {
                    objectName: "sidebarEdge"
                    anchors.right: parent.right
                    width: 9
                    height: parent.height
                    visible: sidebarHost.shown
                    Rectangle {
                        anchors.right: parent.right
                        width: 2
                        height: parent.height
                        color: theme.accent
                        opacity: grab.pressed ? 0.9 : grab.containsMouse ? 0.5 : 0
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                    }
                    MouseArea {
                        id: grab
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: true
                        cursorShape: Qt.SplitHCursor
                        onPressed: sidebarHost.dragging = true
                        onReleased: sidebarHost.dragging = false
                        onCanceled: sidebarHost.dragging = false
                        onPositionChanged: mouse => {
                            if (!pressed)
                                return
                            const x = mapToItem(sidebarHost, mouse.x, 0).x
                            backend.sidebarWidth = Math.min(Math.round(win.rightToLeft ? sidebarHost.width - x : x), win.width * 0.5)
                        }
                        onDoubleClicked: backend.sidebarWidth = 236
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

        StackLayout {
            id: pages
            anchors.fill: parent
            anchors.margins: 16
            currentIndex: win.page

            Item {
                id: chatPage
                // No conversation yet: the composer sits in the middle under a
                // line of text, and moves to the bottom once something is sent.
                readonly property bool empty: transcript.count === 0 && backend.liveText === ""
                // The move is animated only when it happens, not while the
                // composer grows with a longer message.
                property bool settling: false
                onEmptyChanged: { settling = true; settleTimer.restart() }
                Timer { id: settleTimer; interval: 420; onTriggered: chatPage.settling = false }

                Item {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: dock.top
                    anchors.bottomMargin: 12

                    ListView {
                        id: transcript
                        objectName: "transcript"
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(parent.width, win.columnWidth)
                        clip: true
                        spacing: 0
                        // Clear of the buttons in the window's corners.
                        topMargin: 44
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

                                // What Omavibe checked after the agent built something.
                                Column {
                                    visible: row.role === "check"
                                    width: parent.width
                                    spacing: 3
                                    Repeater {
                                        model: row.role === "check" ? row.text.split("\n") : []
                                        delegate: Row {
                                            id: checkRow
                                            required property string modelData
                                            readonly property var parts: modelData.split("\t")
                                            readonly property bool good: parts[0] === "ok"
                                            width: parent.width
                                            spacing: 8
                                            Rectangle {
                                                anchors.verticalCenter: nameLabel.verticalCenter
                                                width: 8
                                                height: 8
                                                radius: 4
                                                color: checkRow.good ? (theme.colors.green || theme.accent) : win.danger
                                            }
                                            Label {
                                                id: nameLabel
                                                text: checkRow.parts[1] || ""
                                                font.pixelSize: win.small
                                                color: checkRow.good ? win.secondary : win.danger
                                            }
                                            Label {
                                                width: parent.width - x
                                                text: checkRow.parts[2] || ""
                                                visible: text !== ""
                                                font.pixelSize: win.small
                                                color: win.tertiary
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }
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

                    // The empty state: what this is, above the composer.
                    ColumnLayout {
                        id: hero
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 28
                        width: Math.min(parent.width - 32, 560)
                        spacing: 10
                        opacity: chatPage.empty ? 1 : 0
                        visible: opacity > 0
                        Behavior on opacity { NumberAnimation { duration: 240 } }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("What are we building?")
                            // The hero line of omarchy.org: monospace, tight.
                            font.family: theme.monoFamily
                            font.pixelSize: theme.textSize * 2.2
                            font.weight: Font.Medium
                            font.letterSpacing: -0.6
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Describe an app, a web app or a game. Your Omarchy agent builds it, and you run it from here.")
                            color: win.secondary
                            font.pixelSize: win.chatSize
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                        }
                    }
                }

                // Under the composer: the artifact bar, the composer, and ideas
                // for a first message.
                ColumnLayout {
                    id: dock
                    width: Math.min(parent.width, win.columnWidth)
                    x: Math.round((parent.width - width) / 2)
                    spacing: 12
                    y: chatPage.empty ? Math.round(chatPage.height * 0.5 - composer.height / 2 + 24)
                                      : chatPage.height - statusRow.height - 12 - height
                    Behavior on y {
                        enabled: chatPage.settling
                        NumberAnimation { duration: 360; easing.type: Easing.OutCubic }
                    }

                // What the agent just built, and the way to start it.
                Rectangle {
                    id: artifactBar
                    objectName: "artifactBar"
                    visible: backend.artifact.label !== undefined && !backend.busy
                    Layout.fillWidth: true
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
                            objectName: "launcherButton"
                            visible: backend.artifact.kind === "app"
                            text: backend.artifact.launcher ? qsTr("Update in launcher") : qsTr("Add to launcher")
                            onClicked: backend.installToLauncher()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Install into your app launcher (Super+Space)")
                            ToolTip.delay: 600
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
                    Layout.fillWidth: true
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

                    // What to build: it picks the part of the briefing the agent
                    // gets, so it starts at once instead of asking which kind.
                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: chatPage.empty ? 28 : 0
                        opacity: chatPage.empty ? 1 : 0
                        visible: opacity > 0
                        Behavior on opacity { NumberAnimation { duration: 240 } }
                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 8
                            Repeater {
                                model: [
                                    { label: qsTr("New app"), kind: "app" },
                                    { label: qsTr("Web app"), kind: "webapp" },
                                    { label: qsTr("Game"), kind: "game" },
                                    { label: qsTr("Theme"), kind: "theme" },
                                    { label: qsTr("Plugin"), kind: "plugin" }
                                ]
                                delegate: Chip {
                                    required property var modelData
                                    objectName: "kind-" + modelData.kind
                                    text: modelData.label
                                    active: backend.kind === modelData.kind
                                    enabled: backend.agentAvailable
                                    onClicked: {
                                        backend.kind = active ? "" : modelData.kind
                                        messageField.forceActiveFocus()
                                    }
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    id: statusRow
                    anchors.bottom: parent.bottom
                    width: Math.min(parent.width, win.columnWidth)
                    x: Math.round((parent.width - width) / 2)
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
                    // What this conversation builds, when it was chosen.
                    Label {
                        objectName: "kindLabel"
                        visible: backend.kind !== ""
                        text: ({ app: qsTr("New app"), webapp: qsTr("Web app"), game: qsTr("Game"),
                                 theme: qsTr("Theme"), plugin: qsTr("Plugin") })[backend.kind] || ""
                        color: theme.accent
                        font.pixelSize: win.small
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
            }
        }

        // The theme and the background, in the corner.
        ThemeMenu {
            id: themeMenu
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
        }

        // With the sidebar hidden, the way to bring it back.
        IconButton {
            objectName: "sidebarOpen"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 8
            opacity: sidebarHost.shown ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 200 } }
            rows: win.sidebarIcon
            color: win.secondary
            Accessible.name: qsTr("Show the sidebar")
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Show the sidebar (Ctrl+B)")
            ToolTip.delay: 600
            onClicked: backend.sidebarOpen = true
        }

        NumberAnimation { id: pageFade; target: pages; property: "opacity"; from: 0; to: 1; duration: 180 }
            }
        }
    }

    // The zoom level, shown for a moment when it changes.
    Label {
        id: zoomNote
        function show() { opacity = 1; zoomHide.restart() }
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        text: Math.round(backend.zoom * 100) + "%"
        font.family: theme.monoFamily
        padding: 8
        opacity: 0
        visible: opacity > 0
        color: theme.foreground
        background: Rectangle { color: theme.tint(theme.foreground, 0.12); radius: Math.min(4, theme.radius); border.color: theme.tint(theme.foreground, 0.2) }
        Behavior on opacity { NumberAnimation { duration: 250 } }
        Timer { id: zoomHide; interval: 1200; onTriggered: zoomNote.opacity = 0 }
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
        ScaledColumn {
            spacing: 8
            Label { text: qsTr("Keyboard shortcuts"); font.family: theme.monoFamily; font.weight: Font.DemiBold; font.letterSpacing: -0.3; font.pixelSize: theme.textSize * 1.6; Layout.bottomMargin: 6 }
            Label { text: qsTr("Enter  Send message"); font.weight: Font.Normal }
            Label { text: qsTr("Shift+Enter  New line"); font.weight: Font.Normal }
            Label { text: qsTr("Esc  Stop the answer"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+Enter  Run what was built"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+,  Settings"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+B  Show or hide the sidebar"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+wheel, Ctrl+plus/minus, Super+plus/minus  Zoom; Ctrl+0 resets"); font.weight: Font.Normal }
            Label { text: qsTr("F11  Full screen"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+T  Theme and background"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+L  Change the workspace"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+E  Allow or block file edits"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+M  Choose the model"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+N  New conversation"); font.weight: Font.Normal }
            Label { text: qsTr("F2  Rename the conversation"); font.weight: Font.Normal }
            Label { text: qsTr("F1 or Ctrl+?  Show this help"); font.weight: Font.Normal }
            Label { text: qsTr("Ctrl+Q  Quit"); font.weight: Font.Normal }
        }
    }
}
