import QtQuick

Canvas {
    id: canvas
    property var points: []
    implicitHeight: points && points.length >= 2 ? 160 : 0
    visible: points && points.length >= 2
    clip: true
    renderStrategy: Canvas.Immediate
    Component.onCompleted: if (visible) requestPaint()
    onVisibleChanged: if (visible) requestPaint()

    function mapScale() {
        if (!isFinite(width) || !isFinite(height) || !(width > 0) || !(height > 0)) return 0
        return Math.min(width / 960, height / 520)
    }
    function sx(x) {
        return (width - 960 * mapScale()) / 2 + x * mapScale()
    }
    function sy(y) {
        return (height - 520 * mapScale()) / 2 + y * mapScale()
    }

    onPaint: {
        if (width <= 0 || height <= 0 || !backend || !backend.mapReady
            || !points || points.length < 2) return
        var ctx = getContext("2d")
        if (!ctx) return
        var s = mapScale()
        if (!(s > 0) || !isFinite(s)) return
        var dx = (width - 960 * s) / 2
        var dy = (height - 520 * s) / 2
        function px(x) { return dx + x * s }
        function py(y) { return dy + y * s }

        ctx.clearRect(0, 0, width, height)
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

        ctx.beginPath()
        ctx.moveTo(px(points[0][0]), py(points[0][1]))
        for (i = 1; i < points.length; i++) ctx.lineTo(px(points[i][0]), py(points[i][1]))
        ctx.strokeStyle = "rgba(11,61,46,0.7)"
        ctx.lineWidth = 7
        ctx.stroke()
        ctx.beginPath()
        ctx.moveTo(px(points[0][0]), py(points[0][1]))
        for (i = 1; i < points.length; i++) ctx.lineTo(px(points[i][0]), py(points[i][1]))
        ctx.strokeStyle = "#3ee08a"
        ctx.lineWidth = 3.5
        ctx.stroke()
        ctx.beginPath()
        ctx.arc(px(points[0][0]), py(points[0][1]), 4.2, 0, Math.PI * 2)
        ctx.fillStyle = "#1b7f4b"
        ctx.fill()
        var last = points[points.length - 1]
        ctx.beginPath()
        ctx.arc(px(last[0]), py(last[1]), 4.2, 0, Math.PI * 2)
        ctx.fillStyle = "#b23a48"
        ctx.fill()
    }

    onWidthChanged: if (width > 0) requestPaint()
    onHeightChanged: if (height > 0) requestPaint()
    onPointsChanged: if (visible) requestPaint()
    Connections {
        target: backend
        function onRouteResultChanged() { if (visible) canvas.requestPaint() }
    }
}
