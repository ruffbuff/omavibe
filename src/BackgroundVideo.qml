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
            if (mediaStatus === MediaPlayer.LoadedMedia) {
                if (!root.playing)
                    pause()
                root.ready = true
            }
        }
    }

    VideoOutput {
        id: output
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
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
