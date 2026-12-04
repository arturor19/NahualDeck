import QtQuick

/// A loudspeaker: with waves while the band sounds, crossed out when it is cut.
Canvas {
    id: root

    property bool cut: false
    property color color: "#f2f5f7"

    implicitHeight: 26
    implicitWidth: 34

    onColorChanged: requestPaint()
    onCutChanged: requestPaint()
    onPaint: {
        const c = getContext("2d");
        c.reset();
        c.scale(width / 34, height / 26);
        c.fillStyle = root.color;
        c.strokeStyle = root.color;
        c.lineWidth = 2.8;
        c.lineCap = "round";
        c.beginPath();
        c.moveTo(1, 8);
        c.lineTo(7, 8);
        c.lineTo(15, 0);
        c.lineTo(15, 26);
        c.lineTo(7, 18);
        c.lineTo(1, 18);
        c.fill();
        c.beginPath();
        if (root.cut) {
            c.moveTo(20, 7);
            c.lineTo(32, 19);
            c.moveTo(32, 7);
            c.lineTo(20, 19);
        } else {
            c.moveTo(20, 8);
            c.quadraticCurveTo(25, 13, 20, 18);
            c.moveTo(25, 3);
            c.quadraticCurveTo(35, 13, 25, 23);
        }
        c.stroke();
    }
}
