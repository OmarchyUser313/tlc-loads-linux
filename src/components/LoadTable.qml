import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property var loads: []
    property int selectedId: -1
    property int hoveredId: -1
    signal loadClicked(var load)
    signal loadHovered(var load, bool entered)
    implicitHeight: 400

    function scrollToLoad(id) {
        for (var i = 0; i < root.loads.length; i++) {
            if (Number(root.loads[i].id) === Number(id)) {
                tableList.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }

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
                readonly property bool rowSelected: root.selectedId >= 0 && Number(modelData.id) === Number(root.selectedId)
                readonly property bool rowHovered: root.hoveredId >= 0 && Number(modelData.id) === Number(root.hoveredId)
                color: (rowSelected || rowHovered || tableMouse.containsMouse) ? theme.surfaceAlt : "transparent"
                border.color: rowSelected ? theme.accent : theme.border
                border.width: rowSelected ? 2 : 1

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
                    onEntered: root.loadHovered(modelData, true)
                    onExited: root.loadHovered(modelData, false)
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
