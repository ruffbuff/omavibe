import QtQuick
import QtQuick.Controls

// A button that is only a pixel icon. The square around it is the icon plus an
// even margin on every side, so the hover fill sits exactly behind the icon.
// Pressing does not light it further: the icon itself shifts a pixel, which is
// what says it was pressed.
Button {
    id: control

    property var rows: []
    property int pixel: 2
    property color color: Qt.alpha(theme.foreground, 0.72)
    // The even margin around the icon.
    property int margin: 7

    implicitWidth: glyph.implicitWidth + margin * 2
    implicitHeight: glyph.implicitHeight + margin * 2
    padding: 0
    // Material insets a button's background by 6 px above and below, which
    // would turn the square into a rectangle.
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: control.hovered || control.down ? theme.tint(theme.foreground, 0.08) : "transparent"
        border.color: control.visualFocus ? (theme.colors.bright_foreground || theme.foreground) : "transparent"
    }
    // The icon is placed against the button's own size rather than inside its
    // content item, which Material positions by its own rules.
    contentItem: Item {}
    PixelIcon {
        id: glyph
        objectName: "glyph"
        // Centred in the square; pressed, it moves one pixel down and to the right.
        x: Math.round((control.width - width) / 2) + (control.down ? 1 : 0)
        y: Math.round((control.height - height) / 2) + (control.down ? 1 : 0)
        rows: control.rows
        pixel: control.pixel
        color: control.hovered || control.visualFocus ? theme.foreground : control.color
    }
}
