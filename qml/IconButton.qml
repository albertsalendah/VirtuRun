import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// A toolbar button that shows an icon (Material Design icon path data, 24 x 24; Apache-2.0)
// and the name as a tooltip.
ToolButton {
    id: control

    property string path
    property string tip

    focusPolicy: Qt.NoFocus // keep the keyboard on the phone
    implicitWidth: 40
    implicitHeight: 36
    ToolTip.visible: hovered && tip !== ""
    ToolTip.text: tip
    ToolTip.delay: 500

    contentItem: Item {
        Shape {
            anchors.centerIn: parent
            width: 24
            height: 24
            opacity: control.enabled ? 1 : 0.35
            layer.enabled: true
            layer.samples: 4

            ShapePath {
                fillColor: control.palette.buttonText
                strokeColor: "transparent"
                PathSvg { path: control.path }
            }
        }
    }
}
