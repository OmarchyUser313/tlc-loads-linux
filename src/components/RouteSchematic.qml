import QtQuick
import QtQuick.Controls
import "map_zoom.js" as MapZoom

Item {
    id: root
    property var points: []
    property bool fallback: false
    property real zoom: 1.0
    property real panX: 0
    property real panY: 0
    readonly property real minZoom: 1.0
    readonly property real maxZoom: 6.0
    readonly property real zoomStep: 1.25
    implicitHeight: (points && points.length >= 2) ? 160 : 0
    visible: points && points.length >= 2
    clip: true

    onZoomChanged: canvas.requestPaint()
    onPanXChanged: canvas.requestPaint()
    onPanYChanged: canvas.requestPaint()
    onFallbackChanged: canvas.requestPaint()

    function baseScale() { return MapZoom.baseScaleFor(width, height, 960, 520) }
    function mapScale() {
        var s = baseScale()
        if (!(s > 0) || !isFinite(zoom)) return 0
        return s * Math.min(maxZoom, Math.max(minZoom, zoom))
    }
    function applyResult(result) {
        if (!result || !isFinite(result.zoom) || !isFinite(result.panX) || !isFinite(result.panY)) return false
        zoom = Math.min(maxZoom, Math.max(minZoom, result.zoom))
        panX = result.panX
        panY = result.panY
        return true
    }
    function zoomAt(x, y, angle, pixel) {
        var factor = MapZoom.wheelFactor(angle, pixel)
        if (!isFinite(factor) || factor === 1.0) return false
        return applyResult(MapZoom.zoomAt(x, y, width, height, baseScale(), 960, 520,
                                          zoom, factor, minZoom, maxZoom, panX, panY))
    }
    function zoomBy(factor, x, y) {
        return applyResult(MapZoom.zoomAt(x, y, width, height, baseScale(), 960, 520,
                                          zoom, factor, minZoom, maxZoom, panX, panY))
    }
    function panBy(dx, dy) {
        var p = MapZoom.clampPan(panX + dx, panY + dy, width, height, baseScale(), 960, 520, zoom)
        if (p) { panX = p.x; panY = p.y }
    }
    function resetZoom() { zoom = 1.0; panX = 0; panY = 0 }
    function hasViewport() {
        if (!(width > 0) || !(height > 0) || !isFinite(width) || !isFinite(height)) return false
        var s = mapScale()
        return isFinite(s) && s > 0
    }
    function dx() { return (width - 960 * mapScale()) / 2 + panX }
    function dy() { return (height - 520 * mapScale()) / 2 + panY }

    Canvas {
        id: canvas
        anchors.fill: parent
        renderStrategy: Canvas.Immediate
        Component.onCompleted: if (root.visible) requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            if (!root.hasViewport() || !backend || !backend.mapReady
                || !root.points || root.points.length < 2) return
            var ctx = getContext("2d")
            if (!ctx) return
            ctx.clearRect(0, 0, width, height)
            var s = root.mapScale(), ox = root.dx(), oy = root.dy()
            function px(x) { return ox + x * s }
            function py(y) { return oy + y * s }

            ctx.fillStyle = "#081723"
            ctx.fillRect(0, 0, width, height)
            var i, j
            for (i = 0; i < backend.mapLakes.length; i++) {
                var lake = backend.mapLakes[i]
                if (!lake || lake.length < 3) continue
                ctx.beginPath()
                ctx.moveTo(px(lake[0][0]), py(lake[0][1]))
                for (j = 1; j < lake.length; j++) ctx.lineTo(px(lake[j][0]), py(lake[j][1]))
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
                    var ring = state.rings[r]
                    if (!ring || ring.length < 3) continue
                    ctx.beginPath()
                    ctx.moveTo(px(ring[0][0]), py(ring[0][1]))
                    for (j = 1; j < ring.length; j++) ctx.lineTo(px(ring[j][0]), py(ring[j][1]))
                    ctx.closePath()
                    ctx.fillStyle = "#173a48"
                    ctx.fill()
                    ctx.strokeStyle = "#557f8c"
                    ctx.lineWidth = 1.1
                    ctx.stroke()
                }
            }

            var pts = root.points
            ctx.beginPath()
            ctx.moveTo(px(pts[0][0]), py(pts[0][1]))
            for (i = 1; i < pts.length; i++) ctx.lineTo(px(pts[i][0]), py(pts[i][1]))
            ctx.strokeStyle = "rgba(11,61,46,0.7)"
            ctx.lineWidth = 7
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(px(pts[0][0]), py(pts[0][1]))
            for (i = 1; i < pts.length; i++) ctx.lineTo(px(pts[i][0]), py(pts[i][1]))
            if (typeof ctx.setLineDash === "function") ctx.setLineDash(root.fallback ? [7, 5] : [])
            ctx.strokeStyle = root.fallback ? "#ffb454" : "#3ee08a"
            ctx.lineWidth = 3.5
            ctx.stroke()
            if (typeof ctx.setLineDash === "function") ctx.setLineDash([])
            ctx.beginPath()
            ctx.arc(px(pts[0][0]), py(pts[0][1]), 4.2, 0, Math.PI * 2)
            ctx.fillStyle = "#1b7f4b"
            ctx.fill()
            var last = pts[pts.length - 1]
            ctx.beginPath()
            ctx.arc(px(last[0]), py(last[1]), 4.2, 0, Math.PI * 2)
            ctx.fillStyle = "#b23a48"
            ctx.fill()
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        preventStealing: true
        property real pressX: 0
        property real pressY: 0
        onPressed: (mouse) => { pressX = mouse.x; pressY = mouse.y }
        onPositionChanged: (mouse) => {
            if (!pressed) return
            root.panBy(mouse.x - pressX, mouse.y - pressY)
            pressX = mouse.x
            pressY = mouse.y
        }
        onWheel: (wheel) => {
            root.zoomAt(wheel.x, wheel.y, wheel.angleDelta.y, wheel.pixelDelta.y)
            wheel.accepted = true
        }
    }

    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 4
        spacing: 2
        Button { text: "−"; implicitWidth: 24; implicitHeight: 22; padding: 0; font.pixelSize: 12; onClicked: root.zoomBy(1.0 / root.zoomStep, root.width / 2, root.height / 2) }
        Button { text: "Reset"; implicitHeight: 22; padding: 4; font.pixelSize: 10; onClicked: root.resetZoom() }
        Button { text: "+"; implicitWidth: 24; implicitHeight: 22; padding: 0; font.pixelSize: 12; onClicked: root.zoomBy(root.zoomStep, root.width / 2, root.height / 2) }
    }

    onWidthChanged: if (width > 0) canvas.requestPaint()
    onHeightChanged: if (height > 0) canvas.requestPaint()
    onPointsChanged: if (visible) canvas.requestPaint()
    Connections {
        target: backend
        function onRouteResultChanged() { if (root.visible) canvas.requestPaint() }
    }
}
