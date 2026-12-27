import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property var loads: []
    signal loadClicked(var load)
    implicitHeight: 400

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 28
            color: theme.surface
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8
                Text { Layout.fillWidth: true; text: "Lane"; color: theme.muted; font.pixelSize: 10; font.bold: true }
                Text { Layout.preferredWidth: 84; text: "Equipment"; color: theme.muted; font.pixelSize: 10; font.bold: true }
                Text { Layout.preferredWidth: 104; text: "Pickup"; color: theme.muted; font.pixelSize: 10; font.bold: true }
                Text { Layout.preferredWidth: 78; text: "Rate"; color: theme.muted; font.pixelSize: 10; font.bold: true }
                Text { Layout.preferredWidth: 64; text: "Miles"; color: theme.muted; font.pixelSize: 10; font.bold: true }
            }
        }

        ListView {
            id: tableList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.loads
            spacing: 0
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                width: tableList.width
                height: 38
                color: tableMouse.containsMouse ? theme.surfaceAlt : "transparent"
                border.color: theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: modelData.origin + " → " + modelData.dest
                        color: theme.foreground
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.preferredWidth: 84
                        text: modelData.equip || "—"
                        color: theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.preferredWidth: 104
                        text: modelData.pickup || "—"
                        color: theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.preferredWidth: 78
                        text: modelData.rate > 0 ? "$" + modelData.rate : (modelData.rateNote || "Rate not posted")
                        color: modelData.rate > 0 ? theme.accent : theme.warning
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.preferredWidth: 64
                        text: modelData.miles ? modelData.miles + " mi" : "—"
                        color: theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                }

                MouseArea {
                    id: tableMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.loadClicked(modelData)
                }
            }

            Text {
                visible: root.loads.length === 0
                anchors.centerIn: parent
                text: "No loads match the active filters."
                color: theme.muted
                font.pixelSize: 12
            }
        }
    }
}
