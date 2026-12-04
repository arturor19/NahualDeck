import QtQuick

/// Headphones, drawn: the fonts of phones and tablets do not all have such a glyph.
Canvas {
    id: root

    property color color: "#f2f5f7"

    implicitHeight: 22
    implicitWidth: 26

    onColorChanged: requestPaint()
    onPaint: {
        const c = getContext("2d");
        c.reset();
        c.scale(width / 26, height / 22);
        c.strokeStyle = root.color;
        c.fillStyle = root.color;
        c.lineWidth = 2.6;
        c.beginPath();
        c.arc(13, 12, 10, Math.PI, 0, false);
        c.stroke();
        c.fillRect(1.5, 11, 6, 10);
        c.fillRect(18.5, 11, 6, 10);
    }
}
