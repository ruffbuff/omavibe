import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import QtMultimedia

// A looping ASCII video behind the chat. Optionally recoloured with the
// theme's accent, so it follows the theme like everything else, and veiled
// with the window's own background (strongest where the text is) so the text
// on top always reads, on dark and light themes alike. It only plays while
// `playing` is true; otherwise it holds its frame, so an idle window costs
// nothing.
Item {
    id: root
    property url source
    property bool playing: false
    property bool matchTheme: true
    // How much of the window's color covers the video in the middle and at the
    // edges: more when there is a conversation to read than on the start screen.
    property real veilCenter: 0.82
    property real veilEdge: 0.5
    // True once the first frame is there, so it can fade in rather than pop.
    property bool ready: false

    MediaPlayer {
        id: player
        source: root.source
        videoOutput: output
        loops: MediaPlayer.Infinite
        onMediaStatusChanged: {
            // `playing` may already be true when this is created, which no
            // change signal reports, so the state is set once the media is in.
            if (mediaStatus === MediaPlayer.LoadedMedia) {
                if (root.playing)
                    play()
                else
                    pause()
                root.ready = true
            }
        }
    }

    // The video is drawn at a whole-number zoom and without smoothing, so every
    // ASCII cell stays a crisp block at any window size instead of blurring.
    // The zoom is the smallest that still covers the window; the video is
    // centred and its edges cropped.
    readonly property real videoWidth: output.sourceRect.width > 0 ? output.sourceRect.width : 640
    readonly property real videoHeight: output.sourceRect.height > 0 ? output.sourceRect.height : 360
    readonly property int zoom: Math.max(1, Math.ceil(Math.max(width / videoWidth, height / videoHeight)))

    Item {
        id: stage
        width: root.videoWidth
        height: root.videoHeight
        anchors.centerIn: parent
        scale: root.matchTheme ? 1 : root.zoom
        visible: !root.matchTheme
        layer.enabled: true
        layer.smooth: false
        VideoOutput {
            id: output
            anchors.fill: parent
            fillMode: VideoOutput.Stretch
        }
    }

    // The same picture recoloured: grayed, then tinted with the accent, with a
    // little contrast back so the glyphs still stand out under the veil.
    MultiEffect {
        visible: root.matchTheme
        anchors.centerIn: parent
        width: root.videoWidth * root.zoom
        height: root.videoHeight * root.zoom
        source: stage
        saturation: -1.0
        colorization: 1.0
        colorizationColor: Qt.lighter(theme.accent, 1.3)
        contrast: 0.25
        brightness: theme.light ? 0.05 : 0
    }

    // The window's color over the picture, thickest in the middle where the
    // text sits and thinner toward the edges, where the picture shows.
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

    onPlayingChanged: playing ? player.play() : player.pause()
}
