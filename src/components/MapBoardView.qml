import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property var loads: []
    property var selectedLoad: null
    property var hoveredLoad: null
    property var chainLegs: []
    property string region: "US"
    property real initialZoom: 1.0
    property bool detailVisible: true
    signal loadClicked(var load)
    signal loadHovered(var load)
    signal openFullDetails(var load)
    signal clearSelection()
    implicitHeight: 460

    onSelectedLoadChanged: {
        if (selectedLoad) {
            detailVisible = true
            Qt.callLater(root.scrollToSelected)
        }
    }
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
    function chainIndexOf(id) {
        for (var i = 0; i < (chainLegs || []).length; i++) {
            if (Number(chainLegs[i].id) === Number(id)) return i
        }
        return -1
    }
    function isChainedLoad(id) { return chainIndexOf(id) > 0 }
    function chainSummaryText() {
        if (!chainLegs || chainLegs.length <= 1) return ""
        var parts = []
        for (var i = 1; i < chainLegs.length; i++) {
            parts.push(String(i + 1) + ": " + chainLegs[i].origin + " → " + chainLegs[i].dest)
        }
        return parts.join("  ·  ")
    }
    function scrollToSelected() {
        if (!root.selectedLoad) return
        for (var i = 0; i < root.loads.length; i++) {
            if (Number(root.loads[i].id) === Number(root.selectedLoad.id)) {
                mapLoadList.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }
    function focusLoad(load) { return mapView.focusLoad(load) }
    function applyRegion(name) {
        root.region = name === "Midwest" ? "Midwest" : "US"
        mapView.applyRegion(root.region)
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
                text: "Wheel to zoom · drag to pan · click pin/route · hover to link cards"
                color: theme.muted
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Button {
                text: "Clear selection"
                visible: root.selectedLoad !== null || root.hoveredLoad !== null
                onClicked: {
                    root.clearSelection()
                    root.loadHovered(null)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            SchematicMap {
                id: mapView
                objectName: "boardSchematicMap"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 480
                Layout.minimumHeight: 300
                implicitHeight: 380
                loads: root.loads
                selectedLoad: root.selectedLoad
                hoveredLoad: root.hoveredLoad
                chainLegs: root.chainLegs
                zoom: root.initialZoom
                activeRegion: root.region
                originText: backend.originText
                originRadiusMiles: Number(backend.originRadiusText) || 0
                onLoadClicked: (load) => root.loadClicked(load)
                onLoadHovered: (load) => root.loadHovered(load)
                onClearSelectionRequested: {
                    root.clearSelection()
                    root.loadHovered(null)
                }
                onStateClicked: (state) => {
                    backend.setOriginText(state)
                    backend.setOriginRadiusText("")
                }
            }

            ColumnLayout {
                Layout.preferredWidth: 340
                Layout.minimumWidth: 300
                Layout.maximumWidth: 350
                Layout.fillHeight: true
                spacing: 6

                Rectangle {
                    id: detailCard
                    visible: !!root.selectedLoad && root.detailVisible
                    Layout.fillWidth: true
                    Layout.preferredHeight: detailColumn.implicitHeight + 20
                    color: theme.surfaceAlt
                    border.color: theme.accent
                    border.width: 1
                    radius: 8

                    ColumnLayout {
                        id: detailColumn
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4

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
                            font.pixelSize: 17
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
                        Text {
                            Layout.fillWidth: true
                            visible: root.chainSummaryText() !== ""
                            text: root.chainSummaryText() !== ""
                                  ? ("Chain: " + root.chainSummaryText()) : ""
                            color: theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                        RowLayout {
                            spacing: 6
                            Button {
                                Layout.fillWidth: true
                                text: "Open full load details"
                                onClicked: if (root.selectedLoad) root.openFullDetails(root.selectedLoad)
                            }
                            Button {
                                text: "Clear selection"
                                onClicked: {
                                    root.clearSelection()
                                    root.loadHovered(null)
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: "Loads (" + root.loads.length + ")"
                        color: theme.foreground
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Text {
                        text: "Click a card to focus map"
                        color: theme.muted
                        font.pixelSize: 10
                    }
                }

                ListView {
                    id: mapLoadList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.loads
                    spacing: 4
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: LoadCard {
                        width: mapLoadList.width
                        load: modelData
                        selected: root.selectedLoad !== null && Number(root.selectedLoad.id) === Number(modelData.id)
                        hovered: root.hoveredLoad !== null && Number(root.hoveredLoad.id) === Number(modelData.id)
                        chained: root.isChainedLoad(modelData.id)
                        onClicked: root.loadClicked(modelData)
                        onCardHovered: (load, entered) => root.loadHovered(entered ? load : null)
                    }

                    Text {
                        visible: root.loads.length === 0
                        anchors.centerIn: parent
                        width: parent.width - 24
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: "No loads match the active filters."
                        color: theme.muted
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
