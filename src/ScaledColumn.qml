import QtQuick
import QtQuick.Layouts

// The content of a popup, scaled with the window's zoom. Popups live in the
// overlay, outside the scaled window content, so they scale their own.
Item {
    id: root
    default property alias data: inner.data
    property alias spacing: inner.spacing
    readonly property real zoom: backend.zoom

    implicitWidth: inner.implicitWidth * zoom
    implicitHeight: inner.implicitHeight * zoom

    ColumnLayout {
        id: inner
        width: root.width / root.zoom
        scale: root.zoom
        transformOrigin: Item.TopLeft
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
    }
}
