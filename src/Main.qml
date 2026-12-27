import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "components/map_highlight.js" as MapHighlight

ApplicationWindow {
    id: root
    width: 1280
    height: 840
    minimumWidth: 960
    minimumHeight: 580
    visible: true
    title: "TLC Loads"
    color: theme.background

    property var selectedLoad: null
    property var hoveredLoad: null
    property var activeChainLegs: {
        var target = root.selectedLoad || root.hoveredLoad
        var allCount = backend.allCount
        return root.chainLegsFor(target)
    }
    property bool showMap: false
    property string viewMode: "Cards"

    Shortcut {
        sequence: "Esc"
        onActivated: {
            if (postDialog.opened) { postDialog.close(); return }
            if (bookDialog.opened) { bookDialog.close(); return }
            root.selectLoad(null, false)
        }
    }

    function openPostDialog() { postDialog.openFresh() }
    function openDispatchDialog(load) {
        if (!load || load.status !== "open") return
        bookDialog.openForLoad(load)
    }

    function chainLegsFor(load) {
        if (!load) return []
        var matches = backend.backhaulsQuery(load.dest || "", load.origin || "", 300,
                                             "", Number(load.id))
        return MapHighlight.chainFromMatches(load, matches, 3)
    }
    function isChainedLoad(id) {
        var ids = MapHighlight.chainIds(root.activeChainLegs)
        for (var i = 0; i < ids.length; i++) {
            if (Number(ids[i]) === Number(id)) return true
        }
        return false
    }
    function selectLoad(load, focusMap) {
        root.selectedLoad = load
        if (!load) {
            root.hoveredLoad = null
            return
        }
        root.hoveredLoad = null
        var index = MapHighlight.findLoadIndex(backend.visible, load.id)
        if (index >= 0) {
            if (root.viewMode === "Cards" && loadList)
                loadList.positionViewAtIndex(index, ListView.Contain)
            else if (root.viewMode === "Table" && loadTable)
                loadTable.scrollToLoad(load.id)
        }
        if (focusMap) {
            if (root.viewMode === "Map" && mapBoardView)
                mapBoardView.focusLoad(load)
            else if (root.showMap && miniMap)
                miniMap.focusLoad(load)
        }
    }
    function hoverLoad(load) {
        root.hoveredLoad = load
        if (load && root.viewMode !== "Map") {
            var index = MapHighlight.findLoadIndex(backend.visible, load.id)
            if (index >= 0) {
                if (root.viewMode === "Cards" && loadList)
                    loadList.positionViewAtIndex(index, ListView.Contain)
                else if (root.viewMode === "Table" && loadTable)
                    loadTable.scrollToLoad(load.id)
            }
        }
    }

    Connections {
        target: backend
        function onVisibleChanged() {
            if (!root.selectedLoad) return
            const id = root.selectedLoad.id
            let stillVisible = false
            for (let i = 0; i < backend.visible.length; i++) {
                if (backend.visible[i].id === id) { stillVisible = true; break }
            }
            if (!stillVisible) root.selectedLoad = null
        }
    }

    header: ToolBar {
        background: Rectangle { color: theme.surface }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 12
            Text {
                text: "TLC Loads"
                color: theme.foreground
                font.pixelSize: 20
                font.bold: true
            }
            Text {
                text: backend.allCount + " open"
                color: theme.muted
                font.pixelSize: 12
            }
            FilterButton {
                text: "Table"
                active: root.viewMode === "Table"
                onClicked: root.viewMode = "Table"
            }
            FilterButton {
                text: "Cards"
                active: root.viewMode === "Cards"
                onClicked: root.viewMode = "Cards"
            }
            FilterButton {
                text: "Map"
                active: root.viewMode === "Map"
                onClicked: root.viewMode = "Map"
            }
            Button {
                text: "Post a Load"
                enabled: !backend.offline && backend.configLoaded && api.configLoaded && !api.busy
                onClicked: root.openPostDialog()
            }
            Button {
                text: "Request dispatch"
                enabled: root.selectedLoad !== null && root.selectedLoad.status === "open"
                         && !backend.offline && backend.configLoaded && api.configLoaded && !api.busy
                onClicked: root.openDispatchDialog(root.selectedLoad)
            }
            Item { Layout.fillWidth: true }
            Text {
                text: backend.statusText
                color: backend.offline ? theme.warning : theme.muted
                elide: Text.ElideRight
                Layout.maximumWidth: 360
                font.pixelSize: 12
            }
            Button {
                text: backend.refreshing ? "Refreshing…" : "Refresh"
                enabled: !backend.refreshing
                onClicked: backend.refresh()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            id: filterBar
            Layout.fillWidth: true
            color: theme.surfaceAlt
            implicitHeight: filterColumn.implicitHeight + 24
            clip: true
            ColumnLayout {
                id: filterColumn
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: "Search lane, equipment, company, commodity, status, id…"
                    text: backend.query
                    selectByMouse: true
                    onTextChanged: backend.setQuery(text)
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    FilterButton {
                        text: "All (" + backend.allCount + ")"
                        active: backend.equipment === "All"
                        onClicked: backend.setEquipment("All")
                    }
                    FilterButton {
                        text: "Power Only (" + backend.powerOnlyCount + ")"
                        active: backend.equipment === "Power Only"
                        onClicked: backend.setEquipment("Power Only")
                    }
                    FilterButton {
                        text: "Box Truck (" + backend.boxTruckCount + ")"
                        active: backend.equipment === "Box Truck"
                        onClicked: backend.setEquipment("Box Truck")
                    }
                    FilterButton {
                        text: "Dry Van (" + backend.dryVanCount + ")"
                        active: backend.equipment === "Dry Van"
                        onClicked: backend.setEquipment("Dry Van")
                    }
                    FilterButton {
                        text: "Reefer (" + backend.reeferCount + ")"
                        active: backend.equipment === "Reefer"
                        onClicked: backend.setEquipment("Reefer")
                    }
                    FilterButton {
                        text: "Flatbed (" + backend.flatbedCount + ")"
                        active: backend.equipment === "Flatbed"
                        onClicked: backend.setEquipment("Flatbed")
                    }
                    FilterButton {
                        text: "Hotshot (" + backend.hotshotCount + ")"
                        active: backend.equipment === "Hotshot"
                        onClicked: backend.setEquipment("Hotshot")
                    }
                    FilterButton {
                        text: "Step Deck (" + backend.stepDeckCount + ")"
                        active: backend.equipment === "Step Deck"
                        onClicked: backend.setEquipment("Step Deck")
                    }
                    FilterButton {
                        text: "Straight Truck (" + backend.straightTruckCount + ")"
                        active: backend.equipment === "Straight Truck"
                        onClicked: backend.setEquipment("Straight Truck")
                    }
                    FilterButton {
                        text: "Cargo Van (" + backend.cargoVanCount + ")"
                        active: backend.equipment === "Cargo Van"
                        onClicked: backend.setEquipment("Cargo Van")
                    }
                    FilterButton {
                        text: "Sprinter Van (" + backend.sprinterVanCount + ")"
                        active: backend.equipment === "Sprinter Van"
                        onClicked: backend.setEquipment("Sprinter Van")
                    }
                    FilterButton {
                        text: "Rated Only (" + backend.ratedCount + ")"
                        active: backend.ratedOnly
                        onClicked: backend.setRatedOnly(!backend.ratedOnly)
                    }
                    FilterButton {
                        text: "Unpriced Only (" + backend.unpricedCount + ")"
                        active: backend.unpricedOnly
                        onClicked: backend.setUnpricedOnly(!backend.unpricedOnly)
                    }
                    FilterButton {
                        text: "Saved (" + backend.savedCount + ")"
                        active: backend.savedOnly
                        onClicked: backend.setSavedOnly(!backend.savedOnly)
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: "Size"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    FilterButton {
                        text: "All"
                        active: backend.loadSize === "All"
                        onClicked: backend.setLoadSize("All")
                    }
                    FilterButton {
                        text: "TL"
                        active: backend.loadSize === "TL"
                        onClicked: backend.setLoadSize("TL")
                    }
                    FilterButton {
                        text: "LTL"
                        active: backend.loadSize === "LTL"
                        onClicked: backend.setLoadSize("LTL")
                    }
                    Text {
                        text: "Pickup"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    FilterButton {
                        text: "All"
                        active: backend.pickupWindow === "All"
                        onClicked: backend.setPickupWindow("All")
                    }
                    FilterButton {
                        text: "Today"
                        active: backend.pickupWindow === "Today"
                        onClicked: backend.setPickupWindow("Today")
                    }
                    FilterButton {
                        text: "Tomorrow"
                        active: backend.pickupWindow === "Tomorrow"
                        onClicked: backend.setPickupWindow("Tomorrow")
                    }
                    FilterButton {
                        text: "Next 3 Days"
                        active: backend.pickupWindow === "Next 3 Days"
                        onClicked: backend.setPickupWindow("Next 3 Days")
                    }
                    FilterButton {
                        text: "Reset filters"
                        onClicked: backend.resetFilters()
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: "Max ft"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 92
                        text: backend.maxLengthText
                        selectByMouse: true
                        onTextChanged: backend.setMaxLengthText(text)
                    }
                    Text {
                        text: "Max lb"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 110
                        text: backend.maxWeightText
                        selectByMouse: true
                        onTextChanged: backend.setMaxWeightText(text)
                    }
                    Text {
                        text: "Min $/mi"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 92
                        text: backend.minRpmText
                        selectByMouse: true
                        onTextChanged: backend.setMinRpmText(text)
                    }
                    Text {
                        text: "From"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 130
                        placeholderText: "City, ST"
                        text: backend.originText
                        selectByMouse: true
                        onTextChanged: backend.setOriginText(text)
                    }
                    TextField {
                        width: 62
                        placeholderText: "mi"
                        text: backend.originRadiusText
                        selectByMouse: true
                        onTextChanged: backend.setOriginRadiusText(text)
                    }
                    Text {
                        text: "To"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 130
                        placeholderText: "City, ST"
                        text: backend.destText
                        selectByMouse: true
                        onTextChanged: backend.setDestText(text)
                    }
                    TextField {
                        width: 62
                        placeholderText: "mi"
                        text: backend.destRadiusText
                        selectByMouse: true
                        onTextChanged: backend.setDestRadiusText(text)
                    }
                    Text {
                        visible: backend.blankLengthHidden > 0 || backend.blankWeightHidden > 0
                        text: {
                            var parts = []
                            if (backend.blankLengthHidden > 0)
                                parts.push(backend.blankLengthHidden + " hidden: unreadable truck length")
                            if (backend.blankWeightHidden > 0)
                                parts.push(backend.blankWeightHidden + " hidden: unreadable weight")
                            return parts.join(" · ")
                        }
                        color: theme.warning
                        font.pixelSize: 11
                    }
                    Text {
                        text: "Cost/mi"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 72
                        text: backend.costMiText
                        selectByMouse: true
                        onTextChanged: backend.setCostMiText(text)
                    }
                    Text {
                        text: "MPG"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 62
                        text: backend.mpgText
                        selectByMouse: true
                        onTextChanged: backend.setMpgText(text)
                    }
                    Text {
                        text: "Diesel $/gal"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 76
                        text: backend.dieselText
                        selectByMouse: true
                        onTextChanged: backend.setDieselText(text)
                    }
                    Text {
                        text: "Fixed $/mi"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    TextField {
                        width: 76
                        text: backend.fixedMiText
                        selectByMouse: true
                        onTextChanged: backend.setFixedMiText(text)
                    }
                    Text {
                        text: "Server"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    Text {
                        text: "Use a compatible HTTPS TLC Loads server. The default is the official service. Data and requests go to the server you choose."
                        color: theme.muted
                        font.pixelSize: 11
                    }
                    Text {
                        text: "Server URL"
                        color: theme.muted
                        font.pixelSize: 11
                    }
                    TextField {
                        id: serverField
                        width: 210
                        placeholderText: "https://tlcloads.com"
                        text: backend.serverUrl
                        selectByMouse: true
                        onTextChanged: backend.resetServerTestState()
                        onAccepted: backend.saveServerUrl(text)
                    }
                    FilterButton {
                        text: "Save"
                        onClicked: backend.saveServerUrl(serverField.text)
                    }
                    FilterButton {
                        text: "Reset to default"
                        onClicked: backend.resetServerUrl()
                    }
                    FilterButton {
                        text: "Test connection"
                        onClicked: backend.testServer()
                    }
                    Text {
                        visible: backend.serverTestState !== "idle"
                        text: backend.serverTestState === "loading" ? "Testing connection…"
                            : backend.serverTestState === "ok" ? "Connection OK."
                            : backend.serverTestState === "failed" ? "Connection unavailable." : ""
                        color: backend.serverTestState === "failed" ? theme.warning : theme.muted
                        font.pixelSize: 11
                    }
                    Text {
                        text: "Active: " + backend.serverUrl
                        color: theme.muted
                        font.pixelSize: 11
                    }
                    Text {
                        visible: backend.serverError.length > 0
                        text: backend.serverError
                        color: theme.warning
                        font.pixelSize: 11
                    }
                    Text {
                        text: "Sort"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    ComboBox {
                        model: ["Newest", "Highest Rate", "Best $/mi", "Pickup Soonest", "Shortest Haul", "Shortest Deadhead"]
                        currentIndex: backend.sortMode === "Highest Rate" ? 1
                                    : backend.sortMode === "Best $/mi" ? 2
                                    : backend.sortMode === "Pickup Soonest" ? 3
                                    : backend.sortMode === "Shortest Haul" ? 4
                                    : backend.sortMode === "Shortest Deadhead" ? 5 : 0
                        onActivated: backend.setSortMode(currentText)
                    }
                }
            }
        }

        Rectangle {
            id: mapCard
            Layout.fillWidth: true
            color: theme.surfaceAlt
            visible: backend.mapReady && root.viewMode !== "Map"
            implicitHeight: mapColumn.implicitHeight + 16
            clip: true
            ColumnLayout {
                id: mapColumn
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "Schematic load map"
                        color: theme.foreground
                        font.pixelSize: 12
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Button {
                        text: root.showMap ? "Hide map" : "Show map"
                        onClicked: root.showMap = !root.showMap
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.showMap
                    text: "Wheel to zoom · drag to pan · click a pin/route · hover cards or pins to link. No external tiles."
                    color: theme.muted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
                SchematicMap {
                    id: miniMap
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.showMap ? 250 : 0
                    Layout.minimumHeight: root.showMap ? 250 : 0
                    implicitHeight: 250
                    visible: root.showMap
                    loads: backend.visible
                    selectedLoad: root.selectedLoad
                    hoveredLoad: root.hoveredLoad
                    chainLegs: root.activeChainLegs
                    originText: backend.originText
                    originRadiusMiles: Number(backend.originRadiusText) || 0
                    onLoadClicked: (load) => root.selectLoad(load, false)
                    onLoadHovered: (load) => root.hoverLoad(load)
                    onClearSelectionRequested: root.selectLoad(null, false)
                    onStateClicked: (state) => {
                        backend.setOriginText(state)
                        backend.setOriginRadiusText("")
                    }
                }
            }
        }

        MapBoardView {
            id: mapBoardView
            objectName: "mapBoardView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.viewMode === "Map"
            loads: backend.visible
            selectedLoad: root.selectedLoad
            hoveredLoad: root.hoveredLoad
            chainLegs: root.activeChainLegs
            onLoadClicked: (load) => root.selectLoad(load, false)
            onLoadHovered: (load) => root.hoverLoad(load)
            onClearSelection: root.selectLoad(null, false)
            onOpenFullDetails: (load) => {
                root.selectLoad(load, false)
                root.viewMode = "Cards"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            visible: root.viewMode !== "Map"

            LoadTable {
                id: loadTable
                Layout.preferredWidth: 600
                Layout.fillHeight: true
                visible: root.viewMode === "Table"
                loads: backend.visible
                selectedId: root.selectedLoad ? Number(root.selectedLoad.id) : -1
                hoveredId: root.hoveredLoad ? Number(root.hoveredLoad.id) : -1
                onLoadClicked: (load) => root.selectLoad(load, true)
                onLoadHovered: (load, entered) => root.hoverLoad(entered ? load : null)
            }

            ListView {
                id: loadList
                Layout.preferredWidth: 460
                Layout.fillHeight: true
                visible: root.viewMode !== "Table"
                clip: true
                model: backend.visible
                spacing: 0
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: LoadCard {
                    width: loadList.width
                    load: modelData
                    selected: root.selectedLoad !== null && Number(root.selectedLoad.id) === Number(modelData.id)
                    hovered: root.hoveredLoad !== null && Number(root.hoveredLoad.id) === Number(modelData.id)
                    chained: root.isChainedLoad(modelData.id)
                    onClicked: root.selectLoad(modelData, true)
                    onCardHovered: (load, entered) => root.hoverLoad(entered ? load : null)
                }

                Text {
                    visible: backend.visible.length === 0
                    anchors.centerIn: parent
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: backend.query.length > 0
                          ? "No loads match the search."
                          : "No loads match the active filters."
                    color: theme.muted
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.background
                border.color: theme.border
                border.width: 1

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 18
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    DetailPane {
                        width: parent.width
                        load: root.selectedLoad
                        onOpenLoad: (nextLoad) => root.selectLoad(nextLoad, false)
                        onRequestDispatchRequested: (load) => root.openDispatchDialog(load)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            color: theme.surface
            implicitHeight: footerColumn.implicitHeight + 16
            ColumnLayout {
                id: footerColumn
                anchors.fill: parent
                anchors.margins: 8
                spacing: 3
                Text {
                    id: footerEscrowText
                    Layout.fillWidth: true
                    text: backend.escrowDisclaimer
                    textFormat: Text.PlainText
                    color: theme.warning
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
                Text {
                    id: footerAgencyText
                    Layout.fillWidth: true
                    text: backend.approvalDisclaimer
                    textFormat: Text.PlainText
                    color: theme.muted
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
                Text {
                    Layout.fillWidth: true
                    text: "No card or wallet is needed in this app."
                    textFormat: Text.PlainText
                    color: theme.muted
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
            }
        }
    }

    PostLoadDialog { id: postDialog }
    BookLoadDialog { id: bookDialog }
}
