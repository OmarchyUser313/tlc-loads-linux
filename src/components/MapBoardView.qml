import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property var loads: []
    property var selectedLoad: null
    property string region: "US"
    property real initialZoom: 1.0
    property bool detailVisible: true
    signal loadClicked(var load)
    signal openFullDetails(var load)
    implicitHeight: 460

    onSelectedLoadChanged: if (selectedLoad) detailVisible = true
    onRegionChanged: {
        if (region !== mapView.activeRegion) mapView.applyRegion(region)
        if (initialZoom > 1.0) mapView.zoom = initialZoom
    }
    onInitialZoomChanged: if (initialZoom > 1.0) mapView.zoom = initialZoom

    function rateLine(load) {
        if (!load) return ""
        if (load.rate > 0) return "$" + load.rate + " posted"
        return load.rateNote || "Rate not posted"
    }
    function rpmLine(load) {
        if (!load || !(load.rate > 0) || !(load.miles > 0)) return ""
        return "$" + (Number(load.rate) / Number(load.miles)).toFixed(2) + "/mi"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Board map"
                color: theme.foreground
                font.pixelSize: 14
                font.bold: true
            }
            FilterButton {
                text: "US"
                active: root.region === "US"
                onClicked: {
                    root.region = "US"
                    mapView.applyRegion("US")
                }
            }
            FilterButton {
                text: "Midwest"
                active: root.region === "Midwest"
                onClicked: {
                    root.region = "Midwest"
                    mapView.applyRegion("Midwest")
                }
            }
            Text {
                Layout.fillWidth: true
                text: "Wheel to zoom · drag to pan · click a pin or cluster"
                color: theme.muted
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            SchematicMap {
                id: mapView
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 300
                implicitHeight: 380
                loads: root.loads
                selectedLoad: root.selectedLoad
                zoom: root.initialZoom
                activeRegion: root.region
                originText: backend.originText
                originRadiusMiles: Number(backend.originRadiusText) || 0
                onLoadClicked: (load) => {
                    root.selectedLoad = load
                    root.loadClicked(load)
                }
                onStateClicked: (state) => {
                    backend.setOriginText(state)
                    backend.setOriginRadiusText("")
                }
            }

            Rectangle {
                id: detailCard
                visible: !!root.selectedLoad && root.detailVisible
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: theme.surfaceAlt
                border.color: theme.border
                border.width: 1
                radius: 8

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 5

                    Text {
                        Layout.fillWidth: true
                        text: root.selectedLoad
                              ? (root.selectedLoad.origin + " → " + root.selectedLoad.dest) : ""
                        color: theme.foreground
                        font.pixelSize: 15
                        font.bold: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.selectedLoad ? (root.selectedLoad.company || "") : ""
                        color: theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.rateLine(root.selectedLoad) + "  " + root.rpmLine(root.selectedLoad)
                        color: theme.accent
                        font.pixelSize: 18
                        font.bold: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.selectedLoad
                              ? [root.selectedLoad.pickup || "",
                                 root.selectedLoad.equip || "",
                                 root.selectedLoad.miles ? (root.selectedLoad.miles + " mi") : ""]
                                    .filter(Boolean).join("  ·  ") : ""
                        color: theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.selectedLoad
                              ? [root.selectedLoad.brokerMC || root.selectedLoad.brokerMc || "",
                                 root.selectedLoad.brokerDot ? ("DOT " + root.selectedLoad.brokerDot) : ""]
                                    .filter(Boolean).join("  ·  ") : ""
                        color: theme.muted
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Item { Layout.fillHeight: true }
                    Button {
                        Layout.fillWidth: true
                        text: "Open full load details"
                        onClicked: if (root.selectedLoad) root.openFullDetails(root.selectedLoad)
                    }
                    Button {
                        Layout.fillWidth: true
                        text: "Close map card"
                        onClicked: root.detailVisible = false
                    }
                }
            }
        }
    }
}
