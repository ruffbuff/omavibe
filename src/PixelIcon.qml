import QtQuick

// A small icon drawn from pixels, as Omarchy's own mark is: each "#" in rows
// is one square, so it stays crisp at any size and takes the theme's colors.
Item {
    id: root
    property var rows: []
    property int pixel: 2
    property color color: theme.foreground

    readonly property int columns: rows.length > 0 ? rows[0].length : 0
    implicitWidth: columns * pixel
    implicitHeight: rows.length * pixel

    Repeater {
        model: root.rows.length * root.columns
        delegate: Rectangle {
            required property int index
            readonly property int row: Math.floor(index / root.columns)
            readonly property int column: index % root.columns
            visible: root.rows[row].charAt(column) === "#"
            x: column * root.pixel
            y: row * root.pixel
            width: root.pixel
            height: root.pixel
            color: root.color
        }
    }
}
