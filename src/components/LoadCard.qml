import QtQuick

Item {
    id: card
    property var load
    property bool selected: false
    property bool hovered: false
    property bool chained: false
    signal clicked()
    signal cardHovered(var load, bool entered)
    implicitHeight: content.implicitHeight + 20

    Rectangle {
        anchors.fill: parent
        color: card.selected ? theme.surface : (card.hovered || cardMouse.containsMouse ? theme.surfaceAlt : "transparent")
        border.color: card.selected ? theme.accent : (card.chained ? theme.warning : theme.border)
        border.width: card.selected || card.chained ? 2 : 1
        radius: 4
    }

    Column {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 4

        Text {
            width: parent.width
            text: load ? (load.origin + " → " + load.dest) : ""
            color: theme.foreground
            font.pixelSize: 15
            font.bold: true
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }
        Text {
            width: parent.width
            text: load ? [
                load.equip || "Equipment not shown",
                load.miles ? (load.miles + " mi") : "",
                load.weight || ""
            ].filter(Boolean).join("  ·  ") : ""
            color: theme.muted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }
        Row {
            spacing: 10
            Text {
                width: Math.min(implicitWidth, parent.width * 0.7)
                text: load ? (load.rate > 0 ? "$" + load.rate + " posted" : (load.rateNote || "Rate not posted")) : ""
                color: load && load.rate > 0 ? theme.accent : theme.warning
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Text {
                text: load && load.pickup ? ("Pickup " + load.pickup) : ""
                color: theme.muted
                font.pixelSize: 12
                textFormat: Text.PlainText
            }
        }
        Text {
            width: parent.width
            text: load && load.company ? load.company : ""
            color: theme.muted
            font.pixelSize: 11
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        Text {
            visible: card.chained
            width: parent.width
            text: "Chained next leg"
            color: theme.warning
            font.pixelSize: 10
            font.bold: true
            textFormat: Text.PlainText
        }
    }

    MouseArea {
        id: cardMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: card.clicked()
        onEntered: card.cardHovered(card.load, true)
        onExited: card.cardHovered(card.load, false)
    }
}
