import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool active: false
    implicitHeight: 34
    padding: 10

    contentItem: Text {
        text: control.text
        color: control.active ? theme.background : theme.foreground
        font.pixelSize: 12
        font.bold: control.active
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
    }

    background: Rectangle {
        radius: 6
        color: control.active ? theme.accent : theme.surfaceAlt
        border.color: control.active ? theme.accent : theme.border
        border.width: 1
    }
}
