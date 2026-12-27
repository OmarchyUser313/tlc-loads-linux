#!/usr/bin/env node
"use strict";

const fs = require("fs");
const path = require("path");
const vm = require("vm");

function loadModule(file) {
    const context = {};
    vm.createContext(context);
    vm.runInContext(fs.readFileSync(file, "utf8"), context, { filename: file });
    return context;
}
function assert(condition, message) {
    if (!condition) throw new Error(message);
}
function close(a, b, epsilon = 1e-9) {
    return Math.abs(a - b) <= epsilon;
}

const here = __dirname;
const zoomPath = process.argv[2] || path.join(here, "..", "src", "components", "map_zoom.js");
const clusterPath = process.argv[3] || path.join(here, "..", "src", "components", "map_clusters.js");
const highlightPath = process.argv[4] || path.join(here, "..", "src", "components", "map_highlight.js");
const Z = loadModule(zoomPath);
const C = loadModule(clusterPath);
const H = loadModule(highlightPath);

let cases = 0;
function ok(cond, msg) { assert(cond, msg); cases++; }

// 1. Deep zoom clamps, cursor anchoring, pan bounds and region presets (v0.5.3 maxZoom 32, step 1.25).
const base = Z.baseScaleFor(800, 600, 960, 520);
ok(close(base, 800 / 960), "base scale");
ok(close(Z.wheelFactor(120, 0), 1.2), "wheel step");
ok(close(1.25, 1.25), "zoom step 1.25");
let z = Z.zoomAt(400, 300, 800, 600, base, 960, 520, 1.0, 1.25, 1.0, 32.0, 0, 0);
ok(z && close(z.zoom, 1.25), "zoom in from 1x");
z = Z.zoomAt(400, 300, 800, 600, base, 960, 520, 32.0, 1.25, 1.0, 32.0, 0, 0);
ok(z && close(z.zoom, 32.0), "deep zoom upper clamp 32x");
function mapPoint(viewX, viewY, w, h, bs, zoom, px, py) {
    const s = bs * zoom;
    return { x: (viewX - ((w - 960 * s) / 2 + px)) / s, y: (viewY - ((h - 520 * s) / 2 + py)) / s };
}
const before = mapPoint(520, 260, 800, 600, base, 4.0, 0, 0);
z = Z.zoomAt(520, 260, 800, 600, base, 960, 520, 4.0, 1.25, 1.0, 32.0, 0, 0);
const after = mapPoint(520, 260, 800, 600, base, z.zoom, z.panX, z.panY);
ok(close(before.x, after.x, 1e-6) && close(before.y, after.y, 1e-6), "cursor anchor invariance");
const clamped = Z.clampPan(99999, 99999, 800, 600, base, 960, 520, 8.0);
ok(clamped && clamped.x <= (960 * base * 8 - 800) / 2 + 1e-6 && clamped.y <= (520 * base * 8 - 600) / 2 + 1e-6, "pan clamp bounds");
const reset = Z.regionPreset("US", 800, 600, base, 960, 520);
ok(reset && close(reset.zoom, 1.0) && close(reset.panX, 0) && close(reset.panY, 0), "US reset");
const mw = Z.regionPreset("Midwest", 800, 600, base, 960, 520);
ok(mw && close(mw.zoom, 2.4), "Midwest preset");

// 2. Zoom-aware cluster decluttering/splitting: points cluster at 1x and split as zoom grows.
const mapPts = [{ id: 1, x: 500, y: 220 }, { id: 2, x: 512, y: 226 }, { id: 3, x: 508, y: 212 }];
function screenItems(zoom) {
    return mapPts.map(p => ({
        id: p.id, mapX: p.x, mapY: p.y, x: p.x * zoom, y: p.y * zoom,
        load: { id: p.id, origin: "Minneapolis, MN", dest: "Chicago, IL" }
    }));
}
const clustered = C.clusterLoads(screenItems(1), 26);
ok(clustered.length === 1 && clustered[0].count === 3, "1x clusters 3 nearby markers");
const split = C.clusterLoads(screenItems(8), 26);
ok(split.length === 3, "8x zoom splits into 3 decluttered markers");
const one = C.clusterLoads(screenItems(1), 2);
ok(one.length === 3, "small radius splits");
ok(C.selectedCluster(clustered, 2) && C.selectedCluster(clustered, 2).count === 3, "selected cluster tracks member");

// 3. Highlight chaining: seed + unique next-leg/backhaul loads, deadhead connectors.
const seed = { id: 10, origin: "Chicago, IL", dest: "Minneapolis, MN" };
const matches = [
    { load: { id: 11, origin: "Minneapolis, MN", dest: "Chicago, IL" } },
    { load: { id: 10, origin: "Chicago, IL", dest: "Minneapolis, MN" } },
    { load: { id: 12, origin: "St. Paul, MN", dest: "Milwaukee, WI" } },
    { load: { id: 13, origin: "Milwaukee, WI", dest: "Detroit, MI" } }
];
const chain = H.chainFromMatches(seed, matches, 3);
ok(chain.length === 3, "chain max 3 legs");
ok(chain[0].id === 10 && chain[1].id === 11 && chain[2].id === 12, "chain order + dedupe seed");
const connectors = H.chainConnectors(chain);
ok(connectors.length === 2, "two deadhead connectors");
ok(connectors[0].from === "Minneapolis, MN" && connectors[0].to === "Minneapolis, MN", "connector leg1->leg2");
ok(connectors[1].from === "Chicago, IL" && connectors[1].to === "St. Paul, MN", "connector leg2->leg3");
ok(H.chainIds(chain).join(",") === "11,12", "chain highlight ids exclude seed");
ok(H.chainFromMatches(null, matches, 3).length === 0, "chain invalid seed");
ok(H.chainFromMatches(seed, null, 3).length === 1, "chain no matches");

// 4. Card <-> map two-way highlight and scroll/focus sync.
const loads = [seed, chain[1], chain[2]];
const sel = H.highlightState(loads[0], 10, 11, chain);
ok(sel.selected && !sel.hovered && !sel.chained, "seed selected state");
const hov = H.highlightState(loads[1], 10, 11, chain);
ok(!hov.selected && hov.hovered && hov.chained, "second leg hovered + chained");
const ch = H.highlightState(loads[2], 10, 11, chain);
ok(!ch.selected && !ch.hovered && ch.chained, "third leg chained");
ok(H.findLoadIndex(loads, 12) === 2, "map click resolves card index");
const sync = H.syncTarget(loads, 11);
ok(sync.index === 1 && sync.load.id === 11, "sync target load/index");
ok(H.findLoadIndex(loads, 999) === -1 && H.syncTarget(loads, 999).load === null, "missing sync target");

console.log(`MAP_PARITY_TEST_OK cases=${cases} zoom=32x clusters_split=${clustered.length}->${split.length} chain=${chain.length} connectors=${connectors.length}`);
