// v0.5.3-parity highlight chaining / two-way card-map sync helpers.
// Pure functions shared by QML and the Node regression (tests/test_map_parity.js).

function finiteNumber(value) {
    return typeof value === "number" && Number.isFinite(value);
}

function loadId(load) {
    return load && typeof load === "object" ? Number(load.id) : NaN;
}

// Ordered chain: seed leg first, then unique next-leg/backhaul loads up to maxLegs.
function chainFromMatches(seed, matches, maxLegs) {
    if (!seed || typeof seed !== "object") return [];
    const limit = finiteNumber(maxLegs) && maxLegs >= 2 ? Math.floor(maxLegs) : 3;
    const out = [seed];
    const seen = {};
    const seedId = loadId(seed);
    if (finiteNumber(seedId)) seen[String(seedId)] = true;
    const list = matches && typeof matches.length === "number" ? matches : [];
    for (let i = 0; i < list.length && out.length < limit; i++) {
        const entry = list[i];
        const load = entry && entry.load ? entry.load : entry;
        if (!load || typeof load !== "object") continue;
        const id = loadId(load);
        if (finiteNumber(id) && seen[String(id)]) continue;
        out.push(load);
        if (finiteNumber(id)) seen[String(id)] = true;
    }
    return out;
}

function chainIds(legs) {
    const out = [];
    if (!Array.isArray(legs)) return out;
    for (let i = 1; i < legs.length; i++) {
        const id = loadId(legs[i]);
        if (finiteNumber(id)) out.push(id);
    }
    return out;
}

// Deadhead connector pairs between consecutive chain legs (dest -> next origin).
function chainConnectors(legs) {
    const out = [];
    if (!Array.isArray(legs)) return out;
    for (let i = 0; i + 1 < legs.length; i++) {
        const from = legs[i] && legs[i].dest ? String(legs[i].dest) : "";
        const to = legs[i + 1] && legs[i + 1].origin ? String(legs[i + 1].origin) : "";
        if (!from || !to) continue;
        out.push({ index: i + 1, from: from, to: to });
    }
    return out;
}

// Mutual-exclusion/selection state for one load (card + map share this model).
function highlightState(load, selectedId, hoveredId, legs) {
    const id = loadId(load);
    const selected = finiteNumber(Number(selectedId)) && Number(selectedId) >= 0 && id === Number(selectedId);
    const hovered = finiteNumber(Number(hoveredId)) && Number(hoveredId) >= 0 && id === Number(hoveredId);
    const ids = chainIds(legs);
    return { id: id, selected: selected, hovered: hovered, chained: ids.indexOf(id) >= 0 };
}

function findLoadIndex(loads, id) {
    if (!Array.isArray(loads) || !finiteNumber(Number(id))) return -1;
    const wanted = Number(id);
    for (let i = 0; i < loads.length; i++) {
        if (loadId(loads[i]) === wanted) return i;
    }
    return -1;
}

// Map click/hover -> list sync target: scroll index + focused load.
function syncTarget(loads, id) {
    const index = findLoadIndex(loads, id);
    return index >= 0 ? { index: index, load: loads[index] } : { index: -1, load: null };
}
