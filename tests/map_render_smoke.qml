import QtQuick
import "../src/components"

Item {
    id: smokeRoot
    width: 1200
    height: 600
    property real boardZoom: 1.0

    SchematicMap {
        id: boardMap
        x: 0
        y: 0
        width: 600
        height: 600
        zoom: smokeRoot.boardZoom
        loads: [
            { origin: "Detroit, MI", dest: "Nashville, TN" },
            { origin: "Cleveland, OH", dest: "Miami, FL" }
        ]
        originText: "Detroit, MI"
        originRadiusMiles: 250
    }

    RouteSchematic {
        x: 600
        y: 0
        width: 600
        height: 600
        points: [[100, 100], [220, 170], [410, 300]]
    }
}
