import QtQuick

// An agent's answer: prose and code blocks in order. Used for the finished
// messages and for the one still being written.
Column {
    id: root
    property string text
    property int pixelSize: 12
    spacing: 10

    Repeater {
        model: root.text !== "" ? markdown.blocks(root.text) : []
        delegate: Item {
            id: piece
            required property var modelData
            width: root.width
            height: modelData.code ? code.height : prose.implicitHeight
            MessageText {
                id: prose
                visible: !piece.modelData.code
                width: parent.width
                text: piece.modelData.code ? "" : piece.modelData.text
                pixelSize: root.pixelSize
            }
            CodeBlock {
                id: code
                visible: piece.modelData.code
                width: parent.width
                code: piece.modelData.code ? piece.modelData.text : ""
                language: piece.modelData.language
                pixelSize: root.pixelSize
            }
        }
    }
}
