import QtQuick
import QtMultimedia

// A looping ASCII video behind the chat, dimmed with the window's own
// background so the text on top always reads, on dark and light themes alike.
// It only plays while `playing` is true; otherwise it holds its frame, so an
// idle window costs nothing.
Item {
    id: root
    property url source
    property bool playing: false
    // How much of the window's color covers the video: more when there is a
    // conversation to read than on the empty start screen.
    property real veil: 0.72
    // True once the first frame is there, so it can fade in rather than pop.
    property bool ready: false

    MediaPlayer {
        id: player
        source: root.source
        videoOutput: output
        loops: MediaPlayer.Infinite
        // Not shown as a still until the first frame is decoded.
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
        scale: root.zoom
        layer.enabled: true
        layer.smooth: false
        VideoOutput {
            id: output
            anchors.fill: parent
            fillMode: VideoOutput.Stretch
        }
    }

    // The window's color over the picture.
    Rectangle {
        anchors.fill: parent
        color: theme.background
        opacity: root.veil
        Behavior on opacity { NumberAnimation { duration: 400 } }
    }

    onPlayingChanged: playing ? player.play() : player.pause()
}
