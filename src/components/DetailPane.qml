import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: pane
    property var load
    property bool showBackhauls: false
    property string notice: ""
    property string bhOrigin: ""
    property string bhReturn: ""
    property int bhRadius: 100
    property string bhEquip: "All"
    property int bhSourceId: 0
    property var bhResults: []
    property var truckMath: {
        const revision = backend.costRevision
        return load ? backend.truckMath(load.id) : ({})
    }
    property bool saved: load ? backend.savedIds.indexOf(load.id) >= 0 : false
    signal openLoad(var nextLoad)
    signal requestDispatchRequested(var load)
    spacing: 10

        readonly property var activeRoute: load && backend.routeResult
        && backend.routeResult.loadId === load.id ? backend.routeResult : ({})
    readonly property var activeRates: load && backend.ratesResult
        && backend.ratesResult.loadId === load.id ? backend.ratesResult : ({})
    readonly property bool routeEligible: !!load && backend.routeEligible(load.id)
    readonly property string routeEligibilityNote: !!load ? backend.routeEligibilityNote(load.id) : ""
    readonly property var routePoints: finiteRoutePoints(activeRoute.pointsXY)
    readonly property int routePointCount: routePoints.length

    function finiteRoutePoints(points) {
        let out = []
        if (!points) return out
        for (let i = 0; i < points.length; i++) {
            let point = points[i]
            if (!point || point.length < 2) continue
            let x = Number(point[0])
            let y = Number(point[1])
            if (isFinite(x) && isFinite(y)) out.push([x, y])
        }
        if (out.length <= 512) return out
        let sampled = []
        let step = (out.length - 1) / 511
        for (let index = 0; index < 512; index++) {
            sampled.push(out[Math.round(index * step)])
        }
        return sampled
    }

    onLoadChanged: {
        showBackhauls = false
        notice = ""
        bhResults = []
        bhOrigin = ""
        bhReturn = ""
        bhSourceId = 0
    }

    function runBackhauls() {
        bhResults = backend.backhaulsQuery(bhOrigin, bhReturn, bhRadius,
                                           bhEquip === "All" ? "" : bhEquip,
                                           bhSourceId)
    }

    function seedBackhauls() {
        if (!load) return
        bhOrigin = load.dest || ""
        bhReturn = load.origin || ""
        bhSourceId = load.id
        bhRadius = 100
        bhEquip = (load.equip === "Box Truck" || load.equip === "Power Only")
            ? load.equip : "All"
        showBackhauls = true
        runBackhauls()
    }

    Text {
        Layout.fillWidth: true
        text: load ? (load.origin + " → " + load.dest) : "Select a load"
        color: theme.foreground
        font.pixelSize: 22
        font.bold: true
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }

    Text {
        Layout.fillWidth: true
        visible: load && load.company
        text: load && load.company ? load.company : ""
        color: theme.muted
        font.pixelSize: 13
        textFormat: Text.PlainText
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !!load
        spacing: 8
        Button {
            text: pane.saved ? "★ Saved" : "☆ Save load"
            onClicked: if (pane.load) backend.toggleSaved(pane.load.id)
        }
        Button {
            text: "Copy load summary"
            onClicked: if (pane.load) backend.copyLoadSummary(pane.load.id)
        }
        Button {
            text: "Hide load"
            onClicked: if (pane.load) backend.hideLoad(pane.load.id)
        }
        Button {
            text: "Report load"
            onClicked: pane.notice = "Report noted locally — nothing sent."
        }
    }

    Button {
        Layout.fillWidth: true
        visible: !!load && load.status === "open"
        text: "Request dispatch"
        onClicked: if (pane.load) pane.requestDispatchRequested(pane.load)
    }

    Text {
        Layout.fillWidth: true
        visible: pane.notice !== ""
        text: pane.notice
        color: theme.muted
        font.pixelSize: 11
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }

    Rectangle {
        Layout.fillWidth: true
        visible: !!load
        color: theme.surfaceAlt
        border.color: theme.border
        border.width: 1
        radius: 8
        implicitHeight: rateColumn.implicitHeight + 24
        ColumnLayout {
            id: rateColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: load ? (load.rate > 0 ? "$" + load.rate + " posted" : (load.rateNote || "Rate not posted")) : ""
                color: theme.accent
                font.pixelSize: 24
                font.bold: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                text: "Posted rate is information only. Nothing is booked until it is approved and confirmed."
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: !!load
        color: theme.surfaceAlt
        border.color: theme.border
        border.width: 1
        radius: 8
        implicitHeight: mathColumn.implicitHeight + 24
        ColumnLayout {
            id: mathColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: "Truck math"
                color: theme.foreground
                font.pixelSize: 14
                font.bold: true
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                text: "Cost/mi: $" + Number(pane.truckMath.costPerMile || 0).toFixed(3)
                    + " · miles: " + (pane.truckMath.hasMiles ? pane.truckMath.miles : "—")
                color: theme.muted
                font.pixelSize: 11
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.truckMath.hasNet === true
                text: "Est. net: $" + Number(pane.truckMath.net).toFixed(0)
                    + " · $" + Number(pane.truckMath.rpm).toFixed(2) + "/mi"
                color: theme.accent
                font.pixelSize: 16
                font.bold: true
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.truckMath.hasNet !== true
                text: "Rate not posted or miles unavailable; no net estimate."
                color: theme.muted
                font.pixelSize: 11
                textFormat: Text.PlainText
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: !!load
        color: theme.surfaceAlt
        border.color: theme.border
        border.width: 1
        radius: 8
        implicitHeight: routeColumn.implicitHeight + 24
        ColumnLayout {
            id: routeColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
                        Text {
                Layout.fillWidth: true
                text: "Truck-route estimate"
                color: theme.foreground
                font.pixelSize: 14
                font.bold: true
                textFormat: Text.PlainText
            }
            Button {
                text: backend.routeLoading ? "Loading route…" : "Get route estimate"
                enabled: pane.routeEligible && !backend.routeLoading
                onClicked: if (pane.load && pane.routeEligible) backend.requestRoute(pane.load.id)
            }
            Text {
                Layout.fillWidth: true
                visible: !!load && pane.routeEligibilityNote !== ""
                text: pane.routeEligibilityNote
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: backend.routeError !== ""
                text: backend.routeError
                color: theme.warning
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                text: pane.activeRoute.hasMiles
                    ? (Number(pane.activeRoute.miles).toFixed(1) + " mi"
                        + (pane.activeRoute.hasDriveMinutes
                            ? " · " + Number(pane.activeRoute.driveMinutes) + " min" : ""))
                    : ""
                color: theme.foreground
                font.pixelSize: 16
                font.bold: true
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                text: pane.activeRoute.mode === "fallback_estimate"
                    ? "Fallback estimate — not a routed truck distance."
                    : (pane.activeRoute.mode === "cache" ? "Cached route"
                        : (pane.activeRoute.mode === "valhalla" ? "Valhalla route"
                            : "Route estimate"))
                color: theme.muted
                font.pixelSize: 11
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                    && !!(pane.activeRoute.truckProfile
                        && pane.activeRoute.truckProfile.description)
                text: pane.activeRoute.truckProfile
                    && pane.activeRoute.truckProfile.description
                    ? "Truck profile: " + pane.activeRoute.truckProfile.description : ""
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
                        Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasTolls === true
                text: pane.activeRoute.tollLabel || ""
                color: theme.warning
                font.pixelSize: 12
                font.bold: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
                        Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasTolls === true
                text: pane.activeRoute.tollDetail || ""
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                    && (pane.activeRoute.originApprox === true
                        || pane.activeRoute.destApprox === true)
                text: "State-center estimate: "
                    + (pane.activeRoute.originApprox ? "origin" : "destination")
                    + " is not in the local city index."
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                    && !!pane.activeRoute.osmExtractDate
                text: pane.activeRoute.osmExtractDate
                    ? "Map data extract: " + pane.activeRoute.osmExtractDate : ""
                color: theme.muted
                font.pixelSize: 10
                textFormat: Text.PlainText
            }
                        RouteSchematic {
                Layout.fillWidth: true
                Layout.preferredHeight: pane.routePoints.length >= 2 ? 160 : 0
                Layout.minimumHeight: pane.routePoints.length >= 2 ? 160 : 0
                implicitHeight: 160
                points: pane.routePoints
                fallback: pane.activeRoute.mode === "fallback_estimate"
            }
                        Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true && routePointCount < 2
                text: "Route map unavailable"
                color: theme.muted
                font.pixelSize: 11
                textFormat: Text.PlainText
            }
                        Text {
                Layout.fillWidth: true
                visible: pane.activeRoute.hasMiles === true
                text: pane.activeRoute.attribution
                    || "Route data © OpenStreetMap contributors (ODbL)"
                color: theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Button {
                visible: pane.activeRoute.hasMiles === true
                text: "OpenStreetMap copyright"
                onClicked: backend.openOsmAttribution()
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: !!load
        color: theme.surfaceAlt
        border.color: theme.border
        border.width: 1
        radius: 8
        implicitHeight: ratesColumn.implicitHeight + 24
        ColumnLayout {
            id: ratesColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: "Rate Check"
                color: theme.foreground
                font.pixelSize: 14
                font.bold: true
                textFormat: Text.PlainText
            }
            Button {
                text: backend.ratesLoading ? "Loading observed rates…" : "Check observed rates"
                enabled: !!load && !backend.ratesLoading
                onClicked: if (pane.load) backend.requestRates(pane.load.id)
            }
            Text {
                Layout.fillWidth: true
                visible: backend.ratesError !== ""
                text: backend.ratesError
                color: theme.warning
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRates.ok === true
                text: pane.activeRates.sufficient
                    ? ("Observed n=" + pane.activeRates.n
                        + " · median " + Number(pane.activeRates.median).toFixed(0)
                        + " · range " + Number(pane.activeRates.min).toFixed(0)
                        + "–" + Number(pane.activeRates.max).toFixed(0))
                    : (pane.activeRates.message
                        || "Not enough observed rates on this lane yet (n below 5).")
                color: theme.foreground
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                visible: pane.activeRates.ok === true
                    && !!pane.activeRates.disclaimer
                text: pane.activeRates && pane.activeRates.disclaimer
                    ? String(pane.activeRates.disclaimer) : ""
                color: theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !!load
        spacing: 6
        Rectangle {
            visible: !!load && load.net30
            color: theme.surfaceAlt
            border.color: theme.border
            border.width: 1
            radius: 4
            implicitWidth: net30Tag.implicitWidth + 10
            implicitHeight: net30Tag.implicitHeight + 4
            Text {
                id: net30Tag
                anchors.centerIn: parent
                text: "Net-30 USD"
                color: theme.muted
                font.pixelSize: 10
                textFormat: Text.PlainText
            }
        }
        Rectangle {
            visible: !!load && load.boosted
            color: theme.surfaceAlt
            border.color: theme.border
            border.width: 1
            radius: 4
            implicitWidth: boostedTag.implicitWidth + 10
            implicitHeight: boostedTag.implicitHeight + 4
            Text {
                id: boostedTag
                anchors.centerIn: parent
                text: "Boosted"
                color: theme.muted
                font.pixelSize: 10
                textFormat: Text.PlainText
            }
        }
    }

    Button {
        Layout.fillWidth: true
        visible: !!load && !!load.net30 && backend.factoringUrl !== ""
        text: "Factoring option · Calo Capital"
        onClicked: backend.openFactoring()
    }

    Button {
        Layout.fillWidth: true
        visible: !!load
        text: "Check SAFER / FMCSA"
        onClicked: if (pane.load) backend.openSafer(pane.load.id)
    }

    DetailRow { label: "Equipment"; value: load ? load.equip : "" }
    DetailRow { label: "Distance"; value: load && load.miles ? (load.miles + " mi") : "" }
    DetailRow { label: "Weight"; value: load ? load.weight : "" }
    DetailRow { label: "Truck length"; value: load ? load.truckLength : "" }
    DetailRow { label: "Commodity"; value: load ? load.commodity : "" }
    DetailRow { label: "Terms"; value: load ? (load.terms || (load.net30 ? "net30" : "")) : "" }
    DetailRow { label: "Pickup"; value: load ? load.pickup : "" }
    DetailRow { label: "Status"; value: load ? load.status : "" }
    DetailRow { label: "Posted"; value: load ? load.createdAt : "" }
    DetailRow { label: "Notes"; value: load ? load.notes : "" }
    DetailRow { label: "Posted contact phone"; value: load ? load.brokerPhone : "" }
    DetailRow { label: "Posted contact email"; value: load ? load.brokerEmail : "" }

    RowLayout {
        Layout.fillWidth: true
        visible: !!load
        spacing: 8
        Button {
            text: "Call posted contact"
            visible: !!load && !!load.brokerPhone
            onClicked: if (pane.load) backend.openCall(pane.load.id)
        }
        Button {
            text: "Email posted contact"
            visible: !!load && !!load.brokerEmail
            onClicked: if (pane.load) backend.openEmail(pane.load.id)
        }
    }
    Text {
        Layout.fillWidth: true
        visible: !!load && !!(load && (load.brokerPhone || load.brokerEmail))
        text: "Open only on click. Posted contact details only; no contact telemetry is sent."
        color: theme.muted
        font.pixelSize: 10
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }

    Button {
        Layout.fillWidth: true
        visible: !!load
        text: pane.showBackhauls ? "Hide backhauls" : "Find backhauls from this load"
        onClicked: {
            if (pane.showBackhauls) pane.showBackhauls = false
            else pane.seedBackhauls()
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: pane.showBackhauls
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: "Backhauls use board data and bundled city coordinates only; no network calls."
            color: theme.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }

        TextField {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            placeholderText: "Start city, ST"
            placeholderTextColor: theme.muted
            color: theme.foreground
            background: Rectangle {
                color: theme.background
                border.color: theme.border
                radius: 4
            }
            text: pane.bhOrigin
            selectByMouse: true
            onEditingFinished: pane.bhOrigin = text
        }
        TextField {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            placeholderText: "Return toward city, ST (optional)"
            placeholderTextColor: theme.muted
            color: theme.foreground
            background: Rectangle {
                color: theme.background
                border.color: theme.border
                radius: 4
            }
            text: pane.bhReturn
            selectByMouse: true
            onEditingFinished: pane.bhReturn = text
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ComboBox {
                Layout.preferredWidth: 130
                model: [50, 100, 150, 250]
                currentIndex: pane.bhRadius === 50 ? 0
                            : pane.bhRadius === 150 ? 2
                            : pane.bhRadius === 250 ? 3 : 1
                onActivated: pane.bhRadius = model[currentIndex]
            }
            ComboBox {
                Layout.fillWidth: true
                model: ["All", "Box Truck", "Power Only"]
                currentIndex: pane.bhEquip === "Box Truck" ? 1
                            : pane.bhEquip === "Power Only" ? 2 : 0
                onActivated: pane.bhEquip = currentText
            }
        }
        Button {
            Layout.fillWidth: true
            text: "Find backhauls"
            onClicked: pane.runBackhauls()
        }
        Text {
            Layout.fillWidth: true
            text: pane.bhResults.length + " matching open loads"
            color: theme.foreground
            font.pixelSize: 12
            font.bold: true
            textFormat: Text.PlainText
        }

        Repeater {
            model: pane.bhResults
            delegate: Rectangle {
                Layout.fillWidth: true
                implicitHeight: backhaulColumn.implicitHeight + 16
                color: theme.surfaceAlt
                border.color: theme.border
                border.width: 1
                radius: 6

                ColumnLayout {
                    id: backhaulColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 3

                    Text {
                        Layout.fillWidth: true
                        text: modelData.load.origin + " → " + modelData.load.dest
                        color: theme.foreground
                        font.pixelSize: 13
                        font.bold: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Text {
                        Layout.fillWidth: true
                        text: [
                            modelData.load.rate > 0 ? "$" + modelData.load.rate + " posted"
                                                    : (modelData.load.rateNote || "Rate not posted"),
                            modelData.load.pickup ? "Pickup " + modelData.load.pickup : "",
                            modelData.distanceMiles !== null && modelData.distanceMiles !== undefined
                                ? "~" + modelData.distanceMiles + " mi deadhead (est.)"
                                : "Distance unavailable",
                            modelData.headsBack ? "Heads back toward " + pane.bhReturn : "",
                            modelData.fallback
                                ? "Same-state match — exact city coordinates unavailable" : ""
                        ].filter(Boolean).join("  ·  ")
                        color: theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                    Button {
                        text: "Open details"
                        onClicked: pane.openLoad(modelData.load)
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: "Straight-line distance estimate only — not truck-legal routing or exact road miles."
            color: theme.muted
            font.pixelSize: 10
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: theme.surface
        border.color: theme.border
        border.width: 1
        radius: 8
        implicitHeight: disclaimerColumn.implicitHeight + 20
        ColumnLayout {
            id: disclaimerColumn
            anchors.fill: parent
            anchors.margins: 10
            spacing: 3
            Text {
                id: escrowDisclaimerText
                Layout.fillWidth: true
                text: backend.escrowDisclaimer
                color: theme.warning
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                id: agencyDisclaimerText
                Layout.fillWidth: true
                text: backend.approvalDisclaimer
                color: theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }
    }

    Item { Layout.fillHeight: true }
}
