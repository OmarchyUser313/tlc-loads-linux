import QtQuick
import QtQuick.Controls
import "map_zoom.js" as MapZoom
import "map_clusters.js" as MapClusters

Item {
    id: root
    property var loads: []
    property string originText: ""
    property int originRadiusMiles: 0
    property real zoom: 1.0
    property real panX: 0
    property real panY: 0
    property var selectedLoad: null
    property var hoveredLoad: null
    property string activeRegion: "US"
    readonly property real minZoom: 1.0
    readonly property real maxZoom: 6.0
    readonly property real zoomStep: 1.2
    signal loadClicked(var load)
    signal stateClicked(string state)
    implicitHeight: 250
    clip: true

    Component.onCompleted: canvas.requestPaint()
    onVisibleChanged: {
        if (!visible) {
            mapMouse.dragging = false
            mapMouse.suppressClick = false
        } else {
            canvas.requestPaint()
        }
    }
    onZoomChanged: canvas.requestPaint()
    onPanXChanged: canvas.requestPaint()
    onPanYChanged: canvas.requestPaint()

    function baseScale() {
        return MapZoom.baseScaleFor(width, height, 960, 520)
    }
    function mapScale() {
        var base = baseScale()
        if (!isFinite(base) || !(base > 0) || !isFinite(zoom) || !(zoom >= minZoom)) return 0
        var boundedZoom = Math.min(maxZoom, Math.max(minZoom, zoom))
        var scale = base * boundedZoom
        return isFinite(scale) && scale > 0 ? scale : 0
    }
    function mapDx() {
        var scale = mapScale()
        if (!(scale > 0)) return width / 2
        return (width - 960 * scale) / 2 + panX
    }
    function mapDy() {
        var scale = mapScale()
        if (!(scale > 0)) return height / 2
        return (height - 520 * scale) / 2 + panY
    }
    function toScreenX(x) { return mapDx() + x * mapScale() }
    function toScreenY(y) { return mapDy() + y * mapScale() }

    function applyZoomResult(result) {
        if (!result || !isFinite(result.zoom) || !isFinite(result.panX) || !isFinite(result.panY)) return false
        zoom = Math.min(maxZoom, Math.max(minZoom, result.zoom))
        panX = result.panX
        panY = result.panY
        return true
    }
    function zoomAt(viewX, viewY, angleDeltaY, pixelDeltaY) {
        var factor = MapZoom.wheelFactor(angleDeltaY, pixelDeltaY)
        if (!isFinite(factor) || factor === 1.0) return false
        var result = MapZoom.zoomAt(viewX, viewY, width, height, baseScale(), 960, 520,
                                    zoom, factor, minZoom, maxZoom, panX, panY)
        return applyZoomResult(result)
    }
    function zoomBy(factor, centerX, centerY) {
        var result = MapZoom.zoomAt(centerX, centerY, width, height, baseScale(), 960, 520,
                                    zoom, factor, minZoom, maxZoom, panX, panY)
        return applyZoomResult(result)
    }
    function applyRegion(region) {
        activeRegion = (region === "Midwest" || region === "midwest") ? "Midwest" : "US"
        var preset = MapZoom.regionPreset(activeRegion, width, height, baseScale(), 960, 520)
        if (!preset || !isFinite(preset.zoom) || !isFinite(preset.panX) || !isFinite(preset.panY)) return
        zoom = preset.zoom
        panX = preset.panX
        panY = preset.panY
    }
    function resetZoom() {
        applyRegion(activeRegion)
    }
    function buildClusters() {
        if (!backend || !backend.mapReady) return []
        var scale = mapScale()
        if (!(scale > 0) || !isFinite(scale)) return []
        var items = []
        for (var i = 0; i < loads.length; i++) {
            var load = loads[i]
            var a = backend.mapPointForPlace(load.origin)
            if (!a || a.x === undefined) continue
            items.push({ id: load.id, load: load, x: toScreenX(a.x), y: toScreenY(a.y),
                         mapX: a.x, mapY: a.y })
        }
        return MapClusters.clusterLoads(items, 26)
    }
    function clusterAt(viewX, viewY) {
        return MapClusters.nearestCluster(buildClusters(), viewX, viewY, 24)
    }
    function panBy(dx, dy) {
        if (!isFinite(dx) || !isFinite(dy)) return
        var p = MapZoom.clampPan(panX + dx, panY + dy, width, height, baseScale(),
                                 960, 520, zoom)
        if (!p || !isFinite(p.x) || !isFinite(p.y)) return
        panX = p.x
        panY = p.y
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        renderStrategy: Canvas.Immediate
        Component.onCompleted: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            if (width <= 0 || height <= 0 || !backend || !backend.mapReady) return
            var ctx = getContext("2d")
            if (!ctx) return
            ctx.clearRect(0, 0, width, height)
            var scale = root.mapScale()
            var dx = root.mapDx()
            var dy = root.mapDy()
            function sx(x) { return dx + x * scale }
            function sy(y) { return dy + y * scale }

            ctx.fillStyle = "#081723"
            ctx.fillRect(0, 0, width, height)

            var i, j, ring, pts
            for (i = 0; i < backend.mapLakes.length; i++) {
                pts = backend.mapLakes[i]
                if (!pts || pts.length < 3) continue
                ctx.beginPath()
                ctx.moveTo(sx(pts[0][0]), sy(pts[0][1]))
                for (j = 1; j < pts.length; j++) ctx.lineTo(sx(pts[j][0]), sy(pts[j][1]))
                ctx.closePath()
                ctx.fillStyle = "#0e2b3a"
                ctx.fill()
                ctx.strokeStyle = "#1d4a5b"
                ctx.lineWidth = 1
                ctx.stroke()
            }

            for (i = 0; i < backend.mapStates.length; i++) {
                var state = backend.mapStates[i]
                for (var r = 0; r < state.rings.length; r++) {
                    ring = state.rings[r]
                    if (!ring || ring.length < 3) continue
                    ctx.beginPath()
                    ctx.moveTo(sx(ring[0][0]), sy(ring[0][1]))
                    for (j = 1; j < ring.length; j++) ctx.lineTo(sx(ring[j][0]), sy(ring[j][1]))
                    ctx.closePath()
                    ctx.fillStyle = "#173a48"
                    ctx.fill()
                    ctx.strokeStyle = "#557f8c"
                    ctx.lineWidth = 1.1
                    ctx.stroke()
                }
            }

            if (root.originText !== "" && root.originRadiusMiles > 0) {
                var anchor = backend.mapPointForPlace(root.originText)
                if (anchor && anchor.x !== undefined) {
                    var radius = backend.radiusPixels(anchor.lat, root.originRadiusMiles)
                    // mapPointForPlace returns projected x/y; derive latitude from the projection.
                    ctx.beginPath()
                    ctx.arc(sx(anchor.x), sy(anchor.y), radius * scale, 0, Math.PI * 2)
                    ctx.strokeStyle = "#e7b75b"
                    ctx.lineWidth = 1.5
                    ctx.stroke()
                }
            }

            // Lane reveal only for the active load (selected or hovered).
            // No ambient 120-arc clutter is drawn.
            var active = root.selectedLoad || root.hoveredLoad
            if (active) {
                var activeOrigin = backend.mapPointForPlace(active.origin)
                var activeDest = backend.mapPointForPlace(active.dest)
                if (activeOrigin && activeDest
                    && activeOrigin.x !== undefined && activeDest.x !== undefined) {
                    var ax = sx(activeOrigin.x), ay = sy(activeOrigin.y)
                    var bx = sx(activeDest.x), by = sy(activeDest.y)
                    var len = Math.sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay)) || 1
                    var bend = Math.min(28, len / 4)
                    ctx.beginPath()
                    ctx.moveTo(ax, ay)
                    ctx.quadraticCurveTo((ax + bx) / 2 - (by - ay) / len * bend,
                                         (ay + by) / 2 + (bx - ax) / len * bend,
                                         bx, by)
                    ctx.strokeStyle = "rgba(62,224,138,0.9)"
                    ctx.lineWidth = 2.2
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.arc(ax, ay, 4.4, 0, Math.PI * 2)
                    ctx.fillStyle = "#1b7f4b"
                    ctx.fill()
                    ctx.beginPath()
                    ctx.arc(bx, by, 4.4, 0, Math.PI * 2)
                    ctx.fillStyle = "#b23a48"
                    ctx.fill()
                }
            }

            var clusters = root.buildClusters()
            for (i = 0; i < clusters.length; i++) {
                var cluster = clusters[i]
                var selected = root.selectedLoad && cluster.loads.some(function(item) {
                    return item.id === root.selectedLoad.id
                })
                if (cluster.count > 1) {
                    var pillR = Math.min(20, 8 + Math.log(cluster.count) * 3)
                    ctx.beginPath()
                    ctx.arc(cluster.x, cluster.y, pillR, 0, Math.PI * 2)
                    ctx.fillStyle = selected ? "#e7b75b" : "#3e8fae"
                    ctx.fill()
                    ctx.strokeStyle = "#d7f5ff"
                    ctx.lineWidth = 1.2
                    ctx.stroke()
                    ctx.fillStyle = "#081723"
                    ctx.font = "bold 10px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText(String(cluster.count), cluster.x, cluster.y + 0.5)
                } else if (cluster.loads.length === 1) {
                    var single = cluster.loads[0]
                    ctx.beginPath()
                    ctx.arc(cluster.x, cluster.y, selected ? 4.8 : 3.6, 0, Math.PI * 2)
                    ctx.fillStyle = selected ? "#e7b75b" : "#4ccb86"
                    ctx.fill()
                }
            }
        }
        Connections {
            target: root
            function onLoadsChanged() { canvas.requestPaint() }
            function onOriginTextChanged() { canvas.requestPaint() }
            function onOriginRadiusMilesChanged() { canvas.requestPaint() }
            function onSelectedLoadChanged() { canvas.requestPaint() }
            function onHoveredLoadChanged() { canvas.requestPaint() }
        }
        onWidthChanged: if (width > 0) requestPaint()
        onHeightChanged: if (height > 0) requestPaint()
    }

    MouseArea {
        id: mapMouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        preventStealing: true
        property real pressX: 0
        property real pressY: 0
        property bool dragging: false
        property bool suppressClick: false

        onPressed: (mouse) => {
            pressX = mouse.x
            pressY = mouse.y
            dragging = false
            suppressClick = false
        }
        onPositionChanged: (mouse) => {
            if (!pressed) {
                const hover = root.clusterAt(mouse.x, mouse.y)
                root.hoveredLoad = hover && hover.count === 1 ? hover.loads[0].load : null
                return
            }
            if (root.zoom <= root.minZoom) return
            if (!dragging && (Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY)) > 3) {
                dragging = true
            }
            if (dragging) {
                root.panBy(mouse.x - pressX, mouse.y - pressY)
                pressX = mouse.x
                pressY = mouse.y
            }
        }
        onReleased: {
            if (dragging) suppressClick = true
            dragging = false
        }
        onCanceled: {
            dragging = false
            suppressClick = false
        }
        onExited: {
            root.hoveredLoad = null
            dragging = false
            suppressClick = false
        }
        onEnabledChanged: if (!enabled) {
            dragging = false
            suppressClick = false
        }
        onWheel: (wheel) => {
            root.zoomAt(wheel.x, wheel.y, wheel.angleDelta.y, wheel.pixelDelta.y)
            wheel.accepted = true
        }
        onClicked: (mouse) => {
            if (suppressClick) {
                suppressClick = false
                return
            }
            var cluster = root.clusterAt(mouse.x, mouse.y)
            if (cluster) {
                if (cluster.count > 1 && root.zoom < root.maxZoom - 0.01) {
                    root.zoomBy(1.7, cluster.x, cluster.y)
                    return
                }
                var picked = cluster.loads[0].load
                root.selectedLoad = picked
                root.loadClicked(picked)
                return
            }
            var scale = root.mapScale()
            if (!(scale > 0) || !isFinite(scale)) return
            var mx = (mouse.x - root.mapDx()) / scale
            var my = (mouse.y - root.mapDy()) / scale
            var state = backend.stateAt(mx, my)
            if (state !== "") root.stateClicked(state)
        }
    }

    Row {
        id: zoomControls
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8
        spacing: 4
        Button {
            text: "−"
            implicitWidth: 30
            implicitHeight: 26
            padding: 0
            font.pixelSize: 14
            onClicked: root.zoomBy(1.0 / root.zoomStep, root.width / 2, root.height / 2)
        }
        Button {
            text: root.zoom.toFixed(1) + "x"
            implicitWidth: 48
            implicitHeight: 26
            padding: 0
            font.pixelSize: 11
            onClicked: root.resetZoom()
        }
        Button {
            text: "+"
            implicitWidth: 30
            implicitHeight: 26
            padding: 0
            font.pixelSize: 14
            onClicked: root.zoomBy(root.zoomStep, root.width / 2, root.height / 2)
        }
    }

    Text {
        visible: !backend.mapReady
        anchors.centerIn: parent
        text: "Map data unavailable."
        color: theme.muted
        font.pixelSize: 12
    }
}
