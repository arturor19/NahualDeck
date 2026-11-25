import Mixxx 1.0 as Mixxx
import QtQuick
import "Theme"

/// Pitch-bend arrows for one deck, laid over the edges of its scrolling waveform.
///
/// (Plain chevrons rather than triangles: the phone's default font has no triangle glyphs and
/// draws empty boxes.)
/// Hold an arrow to slow the deck down (left) or speed it up (right); let go and it returns to
/// its normal speed. Used to line up the beats of a song that sounds out of phase: hold until
/// the beat markers meet, release.
///
///     «  ‹   [waveform]   ›  »
///
/// The inner arrow is the gentle nudge (rate_temp_*_small, 2 % by default) and the outer one the
/// strong bend (rate_temp_*, 4 %). Both amounts, and whether they ramp, are set in the deck
/// preferences ("Temporary rate change").
///
/// Anchor it to the waveform of the deck: it only draws the buttons, everything between them
/// stays free for the waveform's own touch gestures.
Item {
    id: root

    required property string group
    property color accent: Theme.blue
    /// Width of one arrow; the height is the waveform's.
    property real buttonWidth: 40
    /// Lets the owner hide the arrows (e.g. decks 3 and 4 while only two decks are shown)
    /// without replacing the "only with a track loaded" rule below.
    property bool shown: true

    visible: shown && trackLoaded.value > 0

    Mixxx.ControlProxy {
        id: trackLoaded

        group: root.group
        key: "track_loaded"
    }

    /// One arrow. `key` is the Mixxx control held while the finger is down.
    component BendButton: Rectangle {
        id: button

        required property string glyph
        required property string key
        property bool strong: false

        readonly property bool held: area.pressed

        // A push button control: 1 while pressed, 0 otherwise.
        function release() {
            proxy.value = 0;
        }

        anchors.bottom: parent.bottom
        anchors.top: parent.top
        border.color: Qt.alpha(root.accent, button.held ? 1.0 : 0.45)
        border.width: 1
        color: button.held ? Qt.alpha(root.accent, 0.85) : "#a016161a"
        radius: 6
        width: root.buttonWidth

        Mixxx.ControlProxy {
            id: proxy

            group: root.group
            key: button.key
        }
        Text {
            anchors.centerIn: parent
            color: button.held ? "#101014" : (button.strong ? "white" : Theme.lightGray2)
            font.pixelSize: button.strong ? 24 : 30
            font.weight: Font.Bold
            text: button.glyph
        }
        MouseArea {
            id: area

            anchors.fill: parent
            // The waveform under the arrows scratches on a drag: keep this touch for the arrow.
            preventStealing: true

            onCanceled: button.release()
            onPressed: proxy.value = 1
            onReleased: button.release()
        }
        // Never leave the deck bent if the arrow disappears while it is held
        // (track ejected, layout change).
        onVisibleChanged: {
            if (!visible)
                release();
        }
        Component.onDestruction: release()
    }

    // Left: slow down. Inner = gentle, outer = strong.
    BendButton {
        anchors.left: parent.left
        anchors.leftMargin: root.buttonWidth + 4
        glyph: "‹"
        key: "rate_temp_down_small"
    }
    BendButton {
        anchors.left: parent.left
        anchors.leftMargin: 2
        glyph: "«"
        key: "rate_temp_down"
        strong: true
    }

    // Right: speed up. Inner = gentle, outer = strong.
    BendButton {
        anchors.right: parent.right
        anchors.rightMargin: root.buttonWidth + 4
        glyph: "›"
        key: "rate_temp_up_small"
    }
    BendButton {
        anchors.right: parent.right
        anchors.rightMargin: 2
        glyph: "»"
        key: "rate_temp_up"
        strong: true
    }
}
