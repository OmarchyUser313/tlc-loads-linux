import QtQuick
import QtQuick.Controls
import "../src/components"

Item {
    id: root
    width: 1280
    height: 800
    property string mode: "table"
    property bool selected: false
    property real boardZoom: 1.0
    property string region: "US"
    property bool detailBackhauls: false
    property var sampleDetail: ({
        id: 1, origin: "Detroit, MI", dest: "Nashville, TN", equip: "Box Truck",
        pickup: "Today", rate: 2400, miles: 540, company: "Northline",
        brokerPhone: "(313) 555-1212", brokerEmail: "broker@example.com",
        weight: "8,000", truckLength: "26 ft", commodity: "General",
        terms: "net30", status: "Open", createdAt: "Today", notes: "",
        net30: true, boosted: false
    })

    property var sampleLoads: [
        { id: 1, origin: "Detroit, MI", dest: "Nashville, TN", equip: "Dry Van",
          pickup: "Today", rate: 2400, miles: 540, company: "Northline",
          brokerMc: "MC 123456", brokerDot: "123456" },
        { id: 2, origin: "Detroit, MI", dest: "Columbus, OH", equip: "Reefer",
          pickup: "Tomorrow", rate: 1250, miles: 205, company: "Northline",
          brokerMc: "MC 123456", brokerDot: "123456" },
        { id: 3, origin: "Detroit, MI", dest: "Chicago, IL", equip: "Flatbed",
          pickup: "Today", rate: 980, miles: 283, company: "Northline" },
        { id: 4, origin: "Cleveland, OH", dest: "Miami, FL", equip: "Dry Van",
          pickup: "Next 3 Days", rate: 3900, miles: 1275, company: "Lakeshore" },
        { id: 5, origin: "Nashville, TN", dest: "Atlanta, GA", equip: "Box Truck",
          pickup: "Today", rate: 1100, miles: 250, company: "Southstar" },
        { id: 6, origin: "Grand Rapids, MI", dest: "Louisville, KY", equip: "Hotshot",
          pickup: "Tomorrow", rate: 1500, miles: 370, company: "Westline" },
        { id: 7, origin: "Toledo, OH", dest: "Indianapolis, IN", equip: "Power Only",
          pickup: "Today", rate: 900, miles: 190, company: "Buckeye" },
        { id: 8, origin: "Cincinnati, OH", dest: "Nashville, TN", equip: "Dry Van",
          pickup: "Next 3 Days", rate: 1650, miles: 290, company: "Buckeye" }
    ]

    Rectangle {
        anchors.fill: parent
        color: theme.background
    }

    LoadTable {
        anchors.fill: parent
        anchors.margins: 24
        visible: root.mode === "table"
        loads: root.sampleLoads
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        visible: root.mode === "cards"
        clip: true
        contentWidth: width
        contentHeight: cardsColumn.implicitHeight

        Column {
            id: cardsColumn
            width: parent.width
            spacing: 8
            Repeater {
                model: root.sampleLoads
                delegate: LoadCard {
                    width: cardsColumn.width
                    load: modelData
                }
            }
        }
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        visible: root.mode === "detail"
        clip: true
        contentWidth: width
        contentHeight: detailPane.implicitHeight
        DetailPane {
            id: detailPane
            objectName: "detailPane"
            width: parent.width
            load: root.sampleDetail
            showBackhauls: root.detailBackhauls
            bhOrigin: "Nashville, TN"
            bhReturn: "Detroit, MI"
        }
    }

    MapBoardView {
        anchors.fill: parent
        anchors.margins: 18
        visible: root.mode === "map"
        loads: root.sampleLoads
        selectedLoad: root.selected ? root.sampleLoads[0] : null
        region: root.region
        initialZoom: root.boardZoom
    }
}
