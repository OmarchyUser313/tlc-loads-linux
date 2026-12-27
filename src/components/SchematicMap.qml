import QtQuick
import QtQuick.Controls
import "map_zoom.js" as MapZoom
import "map_clusters.js" as MapClusters
import "map_highlight.js" as MapHighlight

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
    property var localHoveredLoad: null
    property var chainLegs: []
    property bool chainMode: false
    property string activeRegion: "US"
    readonly property real minZoom: 1.0
    readonly property real maxZoom: 32.0
    readonly property real zoomStep: 1.25
    readonly property var chainColors: ["#e7b75b", "#3ee08a", "#59b7ff", "#ff8a5b", "#c58cff", "#ffd166"]
    property var stateLabels: []
    property int hoverEmitId: -1
    signal loadClicked(var load)
    signal loadHovered(var load)
    signal clearSelectionRequested()
    signal stateClicked(string state)
    implicitHeight: 250
    clip: true

    Component.onCompleted: {
        stateLabels = computeStateLabels()
        canvas.requestPaint()
    }
    onVisibleChanged: {
        if (!visible) {
            mapMouse.dragging = false
            mapMouse.suppressClick = false
            localHoveredLoad = null
        } else {
            canvas.requestPaint()
        }
    }
    onZoomChanged: canvas.requestPaint()
    onPanXChanged: canvas.requestPaint()
    onPanYChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    function baseScale() {
        return MapZoom.baseScaleFor(width, height, 960, 520)
    }
    function hasViewport() { return baseScale() > 0 }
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
    function setZoom(z) {
        var target = Number(z)
        if (!isFinite(target)) return false
        target = Math.min(maxZoom, Math.max(minZoom, target))
        if (!hasViewport()) { zoom = target; return true }
        var p = MapZoom.anchorPan(width / 2, height / 2, width, height, baseScale(), 960, 520,
                                  target, zoom, panX, panY)
        if (!p) return false
        return applyZoomResult({ zoom: target, panX: p.x, panY: p.y })
    }
    function centerOnMapPoint(mx, my, targetZoom) {
        if (!hasViewport()) return false
        var z = Math.min(maxZoom, Math.max(minZoom, isFinite(targetZoom) ? targetZoom : zoom))
        var s = baseScale() * z
        if (!(s > 0)) return false
        var cx = width / 2 - mx * s - (width - 960 * s) / 2
        var cy = height / 2 - my * s - (height - 520 * s) / 2
        var p = MapZoom.clampPan(cx, cy, width, height, baseScale(), 960, 520, z)
        if (!p) return false
        return applyZoomResult({ zoom: z, panX: p.x, panY: p.y })
    }
    function fitToLoadId(id) {
        var load = null
        for (var i = 0; i < loads.length; i++) {
            if (Number(loads[i].id) === Number(id)) { load = loads[i]; break }
        }
        return load ? fitToBoundsOf([load], 1.45, 16) : resetZoom()
    }
    function fitToBoundsOf(list, pad, maxFitZoom) {
        var minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity
        if (!backend || !backend.mapReady) return resetZoom()
        for (var i = 0; i < (list || []).length; i++) {
            var a = backend.mapPointForPlace(list[i].origin)
            var b = backend.mapPointForPlace(list[i].dest)
            if (a && a.x !== undefined) { minX = Math.min(minX, a.x); maxX = Math.max(maxX, a.x); minY = Math.min(minY, a.y); maxY = Math.max(maxY, a.y) }
            if (b && b.x !== undefined) { minX = Math.min(minX, b.x); maxX = Math.max(maxX, b.x); minY = Math.min(minY, b.y); maxY = Math.max(maxY, b.y) }
        }
        if (!isFinite(minX) || !isFinite(minY) || !isFinite(maxX) || !isFinite(maxY)) return resetZoom()
        if (!hasViewport()) return false
        var w = Math.max(24, maxX - minX), h = Math.max(24, maxY - minY)
        var base = baseScale()
        var scaleNeeded = Math.min(width / (w * pad), height / (h * pad))
        var z = Math.min(maxZoom, Math.max(minZoom, scaleNeeded / base))
        if (isFinite(maxFitZoom)) z = Math.min(z, maxFitZoom)
        return centerOnMapPoint((minX + maxX) / 2, (minY + maxY) / 2, z)
    }
    function fit() {
        if (chainLegs && chainLegs.length > 0) return fitToBoundsOf(chainLegs, 1.35, 16)
        if (selectedLoad) return fitToBoundsOf([selectedLoad], 1.45, 16)
        var shown = []
        for (var i = 0; i < Math.min(loads.length, 400); i++) shown.push(loads[i])
        return fitToBoundsOf(shown, 1.05, 4)
    }
    function focusLoad(load) {
        if (!load || !hasViewport() || !backend || !backend.mapReady) return false
        var a = backend.mapPointForPlace(load.origin)
        var b = backend.mapPointForPlace(load.dest)
        var hasA = a && a.x !== undefined
        var hasB = b && b.x !== undefined
        if (!hasA && !hasB) return false
        var mx = hasA && hasB ? (a.x + b.x) / 2 : (hasA ? a.x : b.x)
        var my = hasA && hasB ? (a.y + b.y) / 2 : (hasA ? a.y : b.y)
        return centerOnMapPoint(mx, my, Math.max(zoom, 2.0))
    }
    function applyRegion(region) {
        activeRegion = (region === "Midwest" || region === "midwest") ? "Midwest" : "US"
        if (activeRegion === "US" || !hasViewport()) {
            var preset = MapZoom.regionPreset(activeRegion, width, height, baseScale(), 960, 520)
            if (!preset || !isFinite(preset.zoom) || !isFinite(preset.panX) || !isFinite(preset.panY)) return
            zoom = preset.zoom
            panX = preset.panX
            panY = preset.panY
            return
        }
        // Wide linux map viewport: frame the canonical Midwest/MN corridor at the
        // v0.5.3 2.4x preset zoom, centered so Minneapolis/Chicago/Milwaukee fit.
        var targetZoom = 2.4
        var s = baseScale() * targetZoom
        if (!(s > 0)) return
        var cx = 600.0, cy = 175.0
        var nx = width / 2 - cx * s - (width - 960 * s) / 2
        var ny = height / 2 - cy * s - (height - 520 * s) / 2
        var p = MapZoom.clampPan(nx, ny, width, height, baseScale(), 960, 520, targetZoom)
        zoom = targetZoom
        panX = p ? p.x : 0
        panY = p ? p.y : 0
    }
    function resetZoom() {
        zoom = 1.0
        panX = 0.0
        panY = 0.0
        activeRegion = "US"
        return true
    }
    function panBy(dx, dy) {
        if (!isFinite(dx) || !isFinite(dy)) return
        var p = MapZoom.clampPan(panX + dx, panY + dy, width, height, baseScale(),
                                 960, 520, zoom)
        if (!p || !isFinite(p.x) || !isFinite(p.y)) return
        panX = p.x
        panY = p.y
    }
    function clusterItems() {
        if (!backend || !backend.mapReady) return []
        var scale = mapScale()
        if (!(scale > 0) || !isFinite(scale)) return []
        var items = []
        for (var i = 0; i < loads.length; i++) {
            var load = loads[i]
            var a = backend.mapPointForPlace(load.origin)
            if (!a || a.x === undefined) continue
            items.push({ id: Number(load.id), load: load, x: toScreenX(a.x), y: toScreenY(a.y),
                         mapX: a.x, mapY: a.y })
        }
        return MapClusters.clusterLoads(items, 26)
    }
    function buildClusters() { return clusterItems() }
    function clusterAt(viewX, viewY) {
        return MapClusters.nearestCluster(clusterItems(), viewX, viewY, 26)
    }
    function effectiveHovered() { return hoveredLoad || localHoveredLoad }
    function activeSelectedId() {
        if (selectedLoad) return Number(selectedLoad.id)
        return -1
    }
    function chainIndexOf(id) {
        for (var i = 0; i < (chainLegs || []).length; i++) {
            if (Number(chainLegs[i].id) === Number(id)) return i
        }
        return -1
    }
    function rateText(load) {
        if (!load) return ""
        if (Number(load.rate) > 0) return "$" + Number(load.rate)
        return load.rateNote || "Rate not posted"
    }
    function rateBadgeText(load) {
        if (!load) return ""
        var text = rateText(load)
        if (load.miles && Number(load.miles) > 0) text += " · " + Number(load.miles) + " mi"
        return text
    }
    function shortName(place) {
        var text = String(place || "")
        var comma = text.indexOf(",")
        return comma > 0 ? text.slice(0, comma) : text
    }
    function computeStateLabels() {
        var out = []
        if (!backend || !backend.mapReady) return out
        var states = backend.mapStates || []
        for (var i = 0; i < states.length; i++) {
            var state = states[i]
            if (!state || !state.rings || !state.rings.length) continue
            var largest = null
            for (var r = 0; r < state.rings.length; r++) {
                var ring = state.rings[r]
                if (ring && ring.length > 2 && (!largest || ring.length > largest.length)) largest = ring
            }
            if (!largest) continue
            var sx = 0, sy = 0
            for (var j = 0; j < largest.length; j++) { sx += largest[j][0]; sy += largest[j][1] }
            out.push({ abbr: String(state.abbr || ""), x: sx / largest.length, y: sy / largest.length })
        }
        return out
    }
    function activateLoad(id, x, y) {
        var found = null
        for (var i = 0; i < loads.length; i++) {
            if (Number(loads[i].id) === Number(id)) { found = loads[i]; break }
        }
        if (!found) return false
        if (x !== undefined && y !== undefined) {
            centerOnMapPoint((x - mapDx()) / mapScale(), (y - mapDy()) / mapScale(), zoom)
        }
        loadClicked(found)
        return true
    }
    function distanceToSegment(px, py, ax, ay, bx, by) {
        var dx = bx - ax, dy = by - ay
        var len2 = dx * dx + dy * dy
        if (len2 <= 0.0001) return Math.sqrt((px - ax) * (px - ax) + (py - ay) * (py - ay))
        var t = ((px - ax) * dx + (py - ay) * dy) / len2
        t = Math.max(0, Math.min(1, t))
        var cx = ax + t * dx, cy = ay + t * dy
        return Math.sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy))
    }
    function routeAt(x, y) {
        var s = mapScale()
        if (!(s > 0) || !backend || !backend.mapReady) return null
        var best = null, bestDist = 5.0
        for (var i = 0; i < loads.length; i++) {
            var load = loads[i]
            var a = backend.mapPointForPlace(load.origin)
            var b = backend.mapPointForPlace(load.dest)
            if (!a || !b || a.x === undefined || b.x === undefined) continue
            var d = distanceToSegment(x, y, toScreenX(a.x), toScreenY(a.y), toScreenX(b.x), toScreenY(b.y))
            if (d < bestDist) { bestDist = d; best = load }
        }
        return best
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
            if (!(scale > 0) || !isFinite(scale)) return
            var dx = root.mapDx()
            var dy = root.mapDy()
            function sx(x) { return dx + x * scale }
            function sy(y) { return dy + y * scale }
            function roundRect(x, y, w, h, r) {
                var radius = Math.min(r, w / 2, h / 2)
                ctx.beginPath()
                ctx.moveTo(x + radius, y)
                ctx.lineTo(x + w - radius, y)
                ctx.quadraticCurveTo(x + w, y, x + w, y + radius)
                ctx.lineTo(x + w, y + h - radius)
                ctx.quadraticCurveTo(x + w, y + h, x + w - radius, y + h)
                ctx.lineTo(x + radius, y + h)
                ctx.quadraticCurveTo(x, y + h, x, y + h - radius)
                ctx.lineTo(x, y + radius)
                ctx.quadraticCurveTo(x, y, x + radius, y)
                ctx.closePath()
            }
            function drawPill(text, cx, cy, color, textColor, centered) {
                if (!text) return
                ctx.font = "bold 10px sans-serif"
                var tw = (typeof ctx.measureText === "function") ? ctx.measureText(text).width : text.length * 6.2
                var pw = Math.ceil(tw) + 14
                var ph = 18
                var px = centered ? cx - pw / 2 : cx
                var py = centered ? cy - ph / 2 : cy
                px = Math.max(4, Math.min(width - pw - 4, px))
                py = Math.max(4, Math.min(height - ph - 4, py))
                roundRect(px, py, pw, ph, 6)
                ctx.fillStyle = "rgba(8,23,35,0.94)"
                ctx.fill()
                ctx.strokeStyle = color
                ctx.lineWidth = 1
                ctx.stroke()
                ctx.fillStyle = textColor
                ctx.textAlign = "center"
                ctx.textBaseline = "middle"
                ctx.fillText(text, px + pw / 2, py + ph / 2 + 0.5)
            }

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

            // Faint route lines for every visible load (v0.5.3 map texture, clickable routes).
            ctx.lineWidth = 0.9
            ctx.strokeStyle = "rgba(28,74,87,0.62)"
            for (i = 0; i < loads.length; i++) {
                var rl = loads[i]
                var ra = backend.mapPointForPlace(rl.origin)
                var rb = backend.mapPointForPlace(rl.dest)
                if (!ra || !rb || ra.x === undefined || rb.x === undefined) continue
                ctx.beginPath()
                ctx.moveTo(sx(ra.x), sy(ra.y))
                ctx.lineTo(sx(rb.x), sy(rb.y))
                ctx.stroke()
            }

            var clusters = root.clusterItems()

            // State abbreviations at zoom >= 1.6, decluttered away from markers.
            if (root.zoom >= 1.6 && root.stateLabels && root.stateLabels.length) {
                ctx.font = "bold 9px sans-serif"
                ctx.textAlign = "center"
                ctx.textBaseline = "middle"
                for (i = 0; i < root.stateLabels.length; i++) {
                    var label = root.stateLabels[i]
                    if (!label || !label.abbr) continue
                    var lx = sx(label.x), ly = sy(label.y)
                    if (lx < 12 || ly < 12 || lx > width - 12 || ly > height - 12) continue
                    var blocked = false
                    for (j = 0; j < clusters.length; j++) {
                        if (Math.abs(clusters[j].x - lx) < 20 && Math.abs(clusters[j].y - ly) < 14) { blocked = true; break }
                    }
                    if (blocked) continue
                    ctx.fillStyle = "rgba(159,179,189,0.78)"
                    ctx.fillText(label.abbr, lx, ly)
                }
            }

            if (root.originText !== "" && root.originRadiusMiles > 0) {
                var anchor = backend.mapPointForPlace(root.originText)
                if (anchor && anchor.x !== undefined) {
                    var radius = backend.radiusPixels(anchor.lat, root.originRadiusMiles)
                    ctx.beginPath()
                    ctx.arc(sx(anchor.x), sy(anchor.y), radius * scale, 0, Math.PI * 2)
                    ctx.strokeStyle = "#e7b75b"
                    ctx.lineWidth = 1.5
                    ctx.stroke()
                }
            }

            var active = root.selectedLoad || root.effectiveHovered()
            // Deadhead connector when home/origin context is set.
            if (root.originText !== "" && active) {
                var originAnchor = backend.mapPointForPlace(root.originText)
                var activeOriginPoint = backend.mapPointForPlace(active.origin)
                if (originAnchor && activeOriginPoint && originAnchor.x !== undefined && activeOriginPoint.x !== undefined) {
                    ctx.beginPath()
                    ctx.moveTo(sx(originAnchor.x), sy(originAnchor.y))
                    ctx.lineTo(sx(activeOriginPoint.x), sy(activeOriginPoint.y))
                    if (typeof ctx.setLineDash === "function") ctx.setLineDash([6, 4])
                    ctx.strokeStyle = "#e7b75b"
                    ctx.lineWidth = 2
                    ctx.stroke()
                    if (typeof ctx.setLineDash === "function") ctx.setLineDash([])
                    ctx.beginPath()
                    ctx.arc(sx(originAnchor.x), sy(originAnchor.y), 5.0, 0, Math.PI * 2)
                    ctx.fillStyle = "#e7b75b"
                    ctx.fill()
                    drawPill("Origin", sx(originAnchor.x) + 8, sy(originAnchor.y) - 20, "#e7b75b", "#ffe4a8", false)
                }
            }

            // Highlight chain legs (selected load + next-leg/backhaul matches).
            var chain = root.chainLegs || []
            for (i = 0; i < chain.length; i++) {
                var cl = chain[i]
                var ca = backend.mapPointForPlace(cl.origin)
                var cb = backend.mapPointForPlace(cl.dest)
                if (ca && cb && ca.x !== undefined && cb.x !== undefined) {
                    var color = root.chainColors[i % root.chainColors.length]
                    ctx.beginPath()
                    ctx.moveTo(sx(ca.x), sy(ca.y))
                    ctx.lineTo(sx(cb.x), sy(cb.y))
                    ctx.strokeStyle = color
                    ctx.lineWidth = 3
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.arc(sx(ca.x), sy(ca.y), 6.5, 0, Math.PI * 2)
                    ctx.fillStyle = color
                    ctx.fill()
                    ctx.strokeStyle = "#081723"
                    ctx.lineWidth = 1.2
                    ctx.stroke()
                    ctx.fillStyle = "#081723"
                    ctx.font = "bold 8px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText(String(i + 1), sx(ca.x), sy(ca.y) + 0.5)
                    ctx.beginPath()
                    ctx.arc(sx(cb.x), sy(cb.y), 4.2, 0, Math.PI * 2)
                    ctx.fillStyle = "#b23a48"
                    ctx.fill()
                }
            }
            var connectors = MapHighlight.chainConnectors(chain)
            for (i = 0; i < connectors.length; i++) {
                var fromP = backend.mapPointForPlace(connectors[i].from)
                var toP = backend.mapPointForPlace(connectors[i].to)
                if (fromP && toP && fromP.x !== undefined && toP.x !== undefined) {
                    ctx.beginPath()
                    ctx.moveTo(sx(fromP.x), sy(fromP.y))
                    ctx.lineTo(sx(toP.x), sy(toP.y))
                    if (typeof ctx.setLineDash === "function") ctx.setLineDash([5, 4])
                    ctx.strokeStyle = "#9fb3bd"
                    ctx.lineWidth = 2
                    ctx.stroke()
                    if (typeof ctx.setLineDash === "function") ctx.setLineDash([])
                }
            }

            // Highlighted active route arc + endpoints + rate pill.
            if (active) {
                var activeOrigin = backend.mapPointForPlace(active.origin)
                var activeDest = backend.mapPointForPlace(active.dest)
                if (activeOrigin && activeDest
                    && activeOrigin.x !== undefined && activeDest.x !== undefined) {
                    var ax = sx(activeOrigin.x), ay = sy(activeOrigin.y)
                    var bx = sx(activeDest.x), by = sy(activeDest.y)
                    var len = Math.sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay)) || 1
                    var bend = Math.min(28, len / 4)
                    var mx = (ax + bx) / 2 - (by - ay) / len * bend
                    var my = (ay + by) / 2 + (bx - ax) / len * bend
                    ctx.beginPath()
                    ctx.moveTo(ax, ay)
                    ctx.quadraticCurveTo(mx, my, bx, by)
                    ctx.strokeStyle = "rgba(62,224,138,0.22)"
                    ctx.lineWidth = 9
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.moveTo(ax, ay)
                    ctx.quadraticCurveTo(mx, my, bx, by)
                    ctx.strokeStyle = "#3ee08a"
                    ctx.lineWidth = 3.4
                    ctx.stroke()
                    ctx.beginPath(); ctx.arc(ax, ay, 7.5, 0, Math.PI * 2); ctx.fillStyle = "#0d3b24"; ctx.fill()
                    ctx.beginPath(); ctx.arc(ax, ay, 5.4, 0, Math.PI * 2); ctx.fillStyle = "#1b7f4b"; ctx.fill()
                    ctx.strokeStyle = "#d7f5ff"; ctx.lineWidth = 1.1; ctx.stroke()
                    ctx.beginPath(); ctx.arc(bx, by, 7.5, 0, Math.PI * 2); ctx.fillStyle = "#4a1620"; ctx.fill()
                    ctx.beginPath(); ctx.arc(bx, by, 5.4, 0, Math.PI * 2); ctx.fillStyle = "#b23a48"; ctx.fill()
                    ctx.strokeStyle = "#d7f5ff"; ctx.lineWidth = 1.1; ctx.stroke()
                    drawPill(root.shortName(active.origin) + " → " + root.shortName(active.dest),
                             (ax + bx) / 2, (ay + by) / 2 - 22, "#3ee08a", "#d7f5ff", true)
                    drawPill(root.rateBadgeText(active), ax, ay - 28, "#e7b75b", "#ffe4a8", true)
                }
            }

            var sid = root.activeSelectedId()
            var hover = root.effectiveHovered()
            var hid = hover ? Number(hover.id) : -1
            for (i = 0; i < clusters.length; i++) {
                var cluster = clusters[i]
                var selected = sid >= 0 && cluster.loads.some(function(item) {
                    return Number(item.id) === sid
                })
                var hovered = hid >= 0 && cluster.loads.some(function(item) {
                    return Number(item.id) === hid
                })
                var chained = false
                for (j = 0; j < cluster.loads.length; j++) {
                    if (root.chainIndexOf(cluster.loads[j].id) >= 0) { chained = true; break }
                }
                if (cluster.count > 1) {
                    var pillR = Math.min(20, 8 + Math.log(cluster.count) * 3)
                    ctx.beginPath()
                    ctx.arc(cluster.x, cluster.y, hovered ? pillR + 1.5 : pillR, 0, Math.PI * 2)
                    ctx.fillStyle = selected ? "#e7b75b" : (chained ? "#c58cff" : "#3e8fae")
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
                    ctx.beginPath()
                    ctx.arc(cluster.x, cluster.y, selected || hovered ? 4.8 : 3.6, 0, Math.PI * 2)
                    ctx.fillStyle = selected ? "#e7b75b" : (chained ? "#c58cff" : (hovered ? "#59b7ff" : "#4ccb86"))
                    ctx.fill()
                    ctx.strokeStyle = selected || hovered ? "#d7f5ff" : "rgba(8,23,35,0.8)"
                    ctx.lineWidth = selected || hovered ? 1.2 : 0.8
                    ctx.stroke()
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
            function onLocalHoveredLoadChanged() { canvas.requestPaint() }
            function onChainLegsChanged() { canvas.requestPaint() }
            function onStateLabelsChanged() { canvas.requestPaint() }
        }
    }

    MouseArea {
        id: mapMouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.PointingHandCursor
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
                var hover = root.clusterAt(mouse.x, mouse.y)
                var hoverLoad = hover && hover.count === 1 ? hover.loads[0].load : null
                var hoverId = hoverLoad ? Number(hoverLoad.id) : -1
                if (hoverId !== root.hoverEmitId) {
                    root.hoverEmitId = hoverId
                    root.localHoveredLoad = hoverLoad
                    root.loadHovered(hoverLoad)
                }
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
            root.localHoveredLoad = null
            root.hoverEmitId = -1
            root.loadHovered(null)
        }
        onExited: {
            root.localHoveredLoad = null
            root.hoverEmitId = -1
            root.loadHovered(null)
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
            var scale = root.mapScale()
            if (!(scale > 0) || !isFinite(scale)) return
            var cluster = root.clusterAt(mouse.x, mouse.y)
            if (cluster) {
                if (cluster.count > 1 && root.zoom < root.maxZoom - 0.01) {
                    root.zoomBy(1.7, cluster.x, cluster.y)
                    return
                }
                root.activateLoad(cluster.loads[0].id, mouse.x, mouse.y)
                return
            }
            var onRoute = root.routeAt(mouse.x, mouse.y)
            if (onRoute) {
                root.activateLoad(onRoute.id, mouse.x, mouse.y)
                return
            }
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
        Button {
            text: "Fit"
            implicitHeight: 26
            padding: 6
            font.pixelSize: 11
            onClicked: root.fit()
        }
        Button {
            text: "Reset"
            implicitHeight: 26
            padding: 6
            font.pixelSize: 11
            onClicked: root.resetZoom()
        }
        Button {
            text: "Clear"
            visible: root.selectedLoad !== null || root.hoveredLoad !== null
            implicitHeight: 26
            padding: 6
            font.pixelSize: 11
            onClicked: root.clearSelectionRequested()
        }
    }

    Text {
        visible: !backend || !backend.mapReady
        anchors.centerIn: parent
        text: "Map data unavailable."
        color: theme.muted
        font.pixelSize: 12
    }
}
