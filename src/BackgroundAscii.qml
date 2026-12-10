import QtQuick
import QtQuick.Shapes
import Omachat

// The animated ASCII picture behind the chat, in the theme's colors, with the
// window's own color laid over it: thickest in the middle where the text sits
// and thinner toward the edges, so the text always reads, on dark and light
// themes alike. It moves only while `running`; otherwise it holds its frame.
Item {
    id: root
    property string scene
    property bool running: false
    // How much of the window's color covers the picture in the middle and at
    // the edges: more when there is a conversation to read than on the start screen.
    property real veilCenter: 0.7
    property real veilEdge: 0.35

    AsciiField {
        anchors.fill: parent
        scene: root.scene
        running: root.running
        background: theme.background
        ink: theme.accent
        highlight: theme.foreground
    }

    Shape {
        anchors.fill: parent
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: root.width / 2
                centerY: root.height / 2
                centerRadius: Math.hypot(root.width, root.height) * 0.55
                focalX: centerX
                focalY: centerY
                GradientStop { position: 0.0; color: Qt.alpha(theme.background, root.veilCenter) }
                GradientStop { position: 0.55; color: Qt.alpha(theme.background, root.veilCenter * 0.9 + root.veilEdge * 0.1) }
                GradientStop { position: 1.0; color: Qt.alpha(theme.background, root.veilEdge) }
            }
            PathMove { x: 0; y: 0 }
            PathLine { x: root.width; y: 0 }
            PathLine { x: root.width; y: root.height }
            PathLine { x: 0; y: root.height }
            PathLine { x: 0; y: 0 }
        }
    }
}
