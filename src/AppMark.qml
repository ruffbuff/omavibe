import QtQuick

// The app's mark in pixels, as on its icon: a V for vibe with a spark between
// its arms. Two layers of the same grid, one per colour.
Item {
    id: root
    property int pixel: 2
    implicitWidth: 13 * pixel
    implicitHeight: 10 * pixel

    PixelIcon {
        pixel: root.pixel
        color: "#9ece6a"
        rows: ["##.........##", "##.........##", ".##.......##.", ".##.......##.", "..##.....##..",
               "..##.....##..", "...##...##...", "...##...##...", "....##.##....", ".....###....."]
    }
    PixelIcon {
        pixel: root.pixel
        color: "#e0af68"
        rows: ["......#......", "......#......", "....#####....", "......#......", "......#......",
               ".............", ".............", ".............", ".............", "............."]
    }
}
