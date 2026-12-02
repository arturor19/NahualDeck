import "../Theme"
import QtQuick

/// Flat button with a soft lit outline. The glow is a second translucent border:
/// no shader effects, so it costs the phone next to nothing.
Item {
    id: root

    property color accent: "#6a9fd8"
    property bool lit: false // filled with the accent tint: running, selected, primary
    property bool solid: false // filled with the plain accent (selected pad mode)
    property bool glow: true
    property alias text: label.text
    property alias fontSize: label.font.pixelSize
    property real radius: 12
    property color textColor: "#f2f5f7"
    readonly property bool held: area.pressed
    default property alias content: holder.data

    signal down
    signal up
    signal tapped
    signal longPressed

    opacity: enabled ? 1 : 0.4

    Rectangle {
        anchors.fill: parent
        anchors.margins: -2
        border.color: Qt.alpha(root.accent, root.lit || root.solid ? 0.4 : 0.18)
        border.width: 3
        color: "transparent"
        radius: root.radius + 2
        visible: root.glow && root.enabled
    }
    Rectangle {
        anchors.fill: parent
        border.color: root.glow ? root.accent : "#333c47"
        border.width: 2
        color: root.solid ? root.accent : root.held ? Qt.alpha(root.accent, 0.45) : root.lit ? Qt.alpha(root.accent, 0.22) : "#161b21"
        radius: root.radius
    }
    Text {
        id: label

        anchors.fill: parent
        anchors.margins: 2
        color: root.solid ? "#0b0d10" : root.textColor
        elide: Text.ElideRight
        font.bold: true
        font.family: Theme.fontFamily
        font.pixelSize: 12
        fontSizeMode: Text.Fit
        horizontalAlignment: Text.AlignHCenter
        lineHeight: 0.95
        maximumLineCount: 2
        minimumPixelSize: 7
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
    }
    Item {
        id: holder

        anchors.fill: parent
    }
    // a handler, not a MouseArea: every finger on its own button works at the same time
    // (a MouseArea only follows one touch)
    TapHandler {
        id: area

        property bool longFired: false

        // takes the touch for good: the waveform and the knobs around must not steal it
        gesturePolicy: TapHandler.ReleaseWithinBounds

        onLongPressed: {
            longFired = true;
            root.longPressed();
        }
        onPressedChanged: {
            if (pressed) {
                longFired = false;
                root.down();
            } else {
                root.up();
            }
        }
        onTapped: {
            if (!longFired)
                root.tapped();
        }
    }
}
