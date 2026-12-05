import QtQuick
import QtQuick.Layouts

RowLayout {
    id: row
    property string label: ""
    property string value: ""
    Layout.fillWidth: true
    visible: value.length > 0
    spacing: 12

    Text {
        Layout.preferredWidth: 145
        text: row.label
        color: theme.muted
        font.pixelSize: 12
        textFormat: Text.PlainText
    }
    Text {
        Layout.fillWidth: true
        text: row.value
        color: theme.foreground
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }
}
