import "." as Skin
import "Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Toolbar button that opens a small panel to raise/lower one output gain
/// ([Master],gain for the master, [Master],headGain for the headphones).
/// The controls are audio-taper pots: parameter 0..1 with 0.5 = 0 dB.
Skin.Button {
    id: root

    property color accent: Theme.blue
    required property string ctrlKey
    required property string panelTitle

    function nudge(step) {
        proxy.parameter = Math.max(0, Math.min(1, proxy.parameter + step));
    }

    implicitWidth: 64

    onClicked: panel.opened ? panel.close() : panel.open()

    Mixxx.ControlProxy {
        id: proxy

        group: "[Master]"
        key: root.ctrlKey
    }

    Popup {
        id: panel

        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        modal: false
        padding: 12
        parent: Overlay.overlay
        width: Math.min(parent ? parent.width - 16 : 320, 340)
        z: 900

        background: Rectangle {
            border.color: Qt.alpha(root.accent, 0.55)
            border.width: 2
            color: "#f016161a"
            radius: 14
        }

        // Open right under the button, kept inside the window
        onAboutToShow: {
            const p = root.mapToItem(Overlay.overlay, 0, root.height);
            x = Math.max(8, Math.min(Overlay.overlay.width - width - 8, p.x + root.width / 2 - width / 2));
            y = p.y + 6;
        }

        contentItem: ColumnLayout {
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    color: "white"
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    text: root.panelTitle
                }
                Text {
                    // value is the linear gain: 1.0 = 0 dB
                    readonly property real dB: 20 * Math.log(Math.max(proxy.value, 0.00001)) / Math.LN10

                    color: Theme.lightGray2
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    text: proxy.parameter <= 0.001 ? "-∞ dB" : (dB > 0.05 ? "+" : "") + dB.toFixed(1) + " dB"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.preferredHeight: 44
                    Layout.preferredWidth: 52
                    color: minusArea.pressed ? "#3a3a42" : "#2a2a30"
                    radius: 10

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        text: "−"
                    }
                    MouseArea {
                        id: minusArea

                        anchors.fill: parent

                        onClicked: root.nudge(-0.05)
                    }
                }
                Slider {
                    id: slider

                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    from: 0
                    stepSize: 0.01
                    to: 1
                    value: proxy.parameter

                    background: Rectangle {
                        color: "#101014"
                        height: 8
                        radius: 4
                        width: slider.availableWidth
                        x: slider.leftPadding
                        y: slider.topPadding + slider.availableHeight / 2 - height / 2

                        Rectangle {
                            color: root.accent
                            height: parent.height
                            radius: 4
                            width: slider.visualPosition * parent.width
                        }
                        // 0 dB mark (parameter 0.5)
                        Rectangle {
                            color: "#80ffffff"
                            height: 18
                            width: 2
                            x: parent.width / 2 - 1
                            y: -5
                        }
                    }
                    handle: Rectangle {
                        border.color: root.accent
                        border.width: 2
                        color: slider.pressed ? "#ffffff" : "#e8e8e8"
                        height: 28
                        radius: 14
                        width: 28
                        x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                        y: slider.topPadding + slider.availableHeight / 2 - height / 2
                    }

                    onMoved: proxy.parameter = value
                }
                Rectangle {
                    Layout.preferredHeight: 44
                    Layout.preferredWidth: 52
                    color: plusArea.pressed ? "#3a3a42" : "#2a2a30"
                    radius: 10

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        text: "+"
                    }
                    MouseArea {
                        id: plusArea

                        anchors.fill: parent

                        onClicked: root.nudge(0.05)
                    }
                }
            }
        }
    }
}
