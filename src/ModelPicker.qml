import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Which model the agent uses, and how hard it thinks: a chip in the composer's
// bar that opens a short list above it.
Item {
    id: root
    property color secondary: theme.foreground
    property color tertiary: theme.foreground

    implicitWidth: chip.implicitWidth
    implicitHeight: chip.implicitHeight

    readonly property var sparkRows: ["....#....", ".#..#..#.", "..#.#.#..", "...###...", "#########",
                                       "...###...", "..#.#.#..", ".#..#..#.", "....#...."]
    readonly property var bloomRows: ["...###...", ".##...##.", ".#..#..#.", "#..###..#", "#...#...#",
                                       "#..###..#", ".#..#..#.", ".##...##.", "...###..."]

    // The press that closes the popup (a press outside it) would otherwise be
    // followed by the click that opens it again, so it took two tries.
    property double closedAt: 0
    function open() { if (chip.enabled) popup.open() }
    function toggle() {
        if (popup.opened)
            popup.close()
        else if (Date.now() - closedAt > 250)
            open()
    }
    function effortName(id) {
        switch (id) {
        case "low": return qsTr("Low")
        case "medium": return qsTr("Medium")
        case "high": return qsTr("High")
        case "xhigh": return qsTr("Extra high")
        case "max": return qsTr("Max")
        case "ultra": return qsTr("Ultra")
        default: return qsTr("Default")
        }
    }

    Chip {
        id: chip
        objectName: "modelChip"
        chevron: true
        expanded: popup.opened
        // The agent's mark, in pixels like the rest: Claude's spark, or a
        // hexagonal bloom for Codex.
        iconRows: backend.agent === "claude" ? root.sparkRows : backend.agent === "codex" ? root.bloomRows : []
        iconColor: backend.agent === "claude" ? "#d97757" : theme.foreground
        enabled: !backend.busy && backend.agentAvailable
        text: backend.effort !== "" ? backend.modelName + " · " + root.effortName(backend.effort)
                                    : backend.modelName
        onClicked: root.toggle()
        Accessible.name: qsTr("Model")
        ToolTip.visible: hovered && !popup.opened
        ToolTip.text: qsTr("Choose the model (Ctrl+M)")
        ToolTip.delay: 600
    }

    Popup {
        id: popup
        objectName: "modelPopup"
        // Opens upward with its right edge under the chip's, so it stays inside the window.
        x: root.width - width / backend.zoom
        y: -height / backend.zoom - 6
        width: 420 * backend.zoom
        padding: 8
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: root.closedAt = Date.now()
        onOpened: {
            list.currentIndex = Math.max(0, list.indexOf(backend.model))
            list.forceActiveFocus()
        }
        background: Rectangle {
            radius: theme.radius
            color: theme.background
            border.color: theme.tint(theme.foreground, 0.16)
        }

        contentItem: ScaledColumn {
            spacing: 6

            Label {
                text: qsTr("Model")
                color: root.tertiary
                font.pixelSize: theme.textSize - 1
                Layout.leftMargin: 6
            }
            ListView {
                id: list
                objectName: "modelList"
                Layout.fillWidth: true
                implicitHeight: Math.min(contentHeight, 280)
                clip: true
                model: backend.models
                keyNavigationEnabled: true
                highlightMoveDuration: 0
                function indexOf(id) {
                    for (let i = 0; i < backend.models.length; ++i)
                        if (backend.models[i].id === id)
                            return i
                    return 0
                }
                function choose(i) {
                    backend.model = backend.models[i].id
                }
                Keys.onReturnPressed: { choose(currentIndex); popup.close() }
                Keys.onEnterPressed: { choose(currentIndex); popup.close() }
                Keys.onSpacePressed: choose(currentIndex)

                delegate: Rectangle {
                    id: entry
                    required property int index
                    required property var modelData
                    readonly property bool chosen: modelData.id === backend.model
                    width: ListView.view.width
                    height: entryText.implicitHeight + 14
                    radius: Math.min(4, theme.radius)
                    color: ListView.isCurrentItem ? theme.tint(theme.foreground, 0.12)
                         : hover.hovered ? theme.tint(theme.foreground, 0.08) : "transparent"

                    HoverHandler { id: hover }
                    TapHandler {
                        onTapped: { list.currentIndex = entry.index; list.choose(entry.index); popup.close() }
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 10
                        // A filled square marks the model in use.
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 5
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            color: entry.chosen ? theme.accent : "transparent"
                            border.color: entry.chosen ? theme.accent : root.tertiary
                        }
                        ColumnLayout {
                            id: entryText
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: entry.modelData.name
                                font.weight: entry.chosen ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: entry.modelData.description !== ""
                                text: entry.modelData.description
                                color: root.secondary
                                font.pixelSize: theme.textSize - 1
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }

            Label {
                text: qsTr("Effort")
                color: root.tertiary
                font.pixelSize: theme.textSize - 1
                Layout.leftMargin: 6
                Layout.topMargin: 4
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Layout.bottomMargin: 2
                Repeater {
                    model: [""].concat(backend.efforts)
                    delegate: Chip {
                        required property string modelData
                        text: root.effortName(modelData)
                        active: backend.effort === modelData
                        onClicked: backend.effort = modelData
                    }
                }
            }
        }
    }
}
