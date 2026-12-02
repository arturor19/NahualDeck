import QtQuick

/// Loop icon: two arrows going round. Drawn on a 30x26 grid and scaled to the width.
Canvas {
    id: root

    property color color: "#7fd6c2"

    implicitHeight: 26
    implicitWidth: 30

    onColorChanged: requestPaint()
    onPaint: {
        const c = getContext("2d");
        c.reset();
        c.scale(width / 30, height / 26);
        c.strokeStyle = root.color;
        c.fillStyle = root.color;
        c.lineWidth = 2.5;
        c.beginPath();
        c.moveTo(4, 13);
        c.arcTo(4, 6, 11, 6, 7);
        c.lineTo(20, 6);
        c.moveTo(26, 13);
        c.arcTo(26, 20, 19, 20, 7);
        c.lineTo(10, 20);
        c.stroke();
        c.beginPath();
        c.moveTo(19, 1);
        c.lineTo(27, 6);
        c.lineTo(19, 11);
        c.fill();
        c.beginPath();
        c.moveTo(11, 15);
        c.lineTo(3, 20);
        c.lineTo(11, 25);
        c.fill();
    }
}
