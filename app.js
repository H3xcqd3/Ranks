const searchInput = document.getElementById("search-input");
const tableBody = document.getElementById("players-table-body");
const headerRow = document.getElementById("header-row");
const sortButtons = Array.from(document.querySelectorAll(".sort-button"));
const prevPageButton = document.getElementById("prev-page");
const nextPageButton = document.getElementById("next-page");
const pageInfo = document.getElementById("page-info");
const appVersion = "v10";

const pageSize = 30;
const defaultSource = "ranks.php";
const searchDebounceMs = 250;
const imageBasePath = "../images";

const standaloneNestedKeys = [
    "BuildingsKilled"
];

const combinedVehicleStats = [
    ["VehiclesBought", "Bought"],
    ["VehiclesKilled", "Killed"],
    ["VehiclesLost", "Lost"]
];

const combinedInfantryStats = [
    ["CharactersBought", "Bought"],
    ["InfantryKilled", "Killed"]
];

const sortDefaults = {
    Rank: "asc",
    PlayerName: "asc",
    TotalScore: "desc",
    TotalKills: "desc",
    TotalDeaths: "desc",
    TotalKD: "desc",
    MVP: "desc",
    Games: "desc",
    GDI: "desc",
    NOD: "desc"
};

let currentPlayers = [];
let expandedRowId = null;
let currentPage = 1;
let totalPages = 0;
let matchingCount = 0;
let totalPlayerCount = 0;
let currentQuery = "";
let currentSort = { key: "Rank", direction: "asc" };
let activeController = null;
let searchDebounceId = null;
let activeRequestId = 0;

searchInput.addEventListener("input", () => {
    if (searchDebounceId) {
        clearTimeout(searchDebounceId);
    }

    searchDebounceId = setTimeout(() => {
        currentQuery = searchInput.value.trim();
        currentPage = 1;
        expandedRowId = null;
        loadRanks();
    }, searchDebounceMs);
});

prevPageButton.addEventListener("click", () => {
    if (currentPage <= 1) {
        return;
    }

    currentPage -= 1;
    expandedRowId = null;
    loadRanks();
});

nextPageButton.addEventListener("click", () => {
    if (currentPage >= totalPages) {
        return;
    }

    currentPage += 1;
    expandedRowId = null;
    loadRanks();
});

headerRow.addEventListener("click", (event) => {
    const button = event.target.closest(".sort-button[data-sort-key]");
    if (!button) {
        return;
    }

    const sortKey = button.dataset.sortKey;
    if (!sortKey) {
        return;
    }

    if (currentSort.key === sortKey) {
        currentSort.direction = currentSort.direction === "asc" ? "desc" : "asc";
    } else {
        currentSort = {
            key: sortKey,
            direction: sortDefaults[sortKey] ?? "desc"
        };
    }

    currentPage = 1;
    expandedRowId = null;
    renderSortButtons();
    loadRanks();
});

tableBody.addEventListener("click", (event) => {
    if (event.target.closest("details")) {
        return;
    }

    const row = event.target.closest("tr.player-row[data-row-id]");
    if (!row) {
        return;
    }

    const rowId = row.dataset.rowId;
    expandedRowId = expandedRowId === rowId ? null : rowId;
    renderTable();
});

renderSortButtons();
renderPagination();
bootstrap();

async function bootstrap() {
    setStatus(`Loading ranking data... (${appVersion})`);
    await loadRanks();
}

async function loadRanks() {
    if (!defaultSource) {
        setStatus("No ranking data source was configured.", true);
        return;
    }

    const requestId = ++activeRequestId;

    if (activeController) {
        activeController.abort();
    }

    activeController = typeof AbortController !== "undefined" ? new AbortController() : null;
    let timeoutId = null;

    try {
        const source = buildRanksSource();
        setStatus(`Requesting ${shortSourceLabel(source)}... (${appVersion})`);

        if (activeController) {
            timeoutId = setTimeout(() => activeController.abort(), 15000);
        }

        const response = await fetch(source, {
            cache: "no-store",
            ...(activeController ? { signal: activeController.signal } : {})
        });

        setStatus(`Received response from ${shortSourceLabel(source)}. Reading data... (${appVersion})`);
        const rawText = await response.text();
        setStatus(`Read ${formatInteger(rawText.length)} characters. Parsing JSON... (${appVersion})`);

        if (!response.ok) {
            throw new Error("The ranking data could not be loaded.");
        }

        if (rawText.trim().startsWith("<?php")) {
            throw new Error("ranks.php is not being executed. Open this folder through a PHP web server, not by double-clicking the HTML file.");
        }

        let payload;
        try {
            payload = JSON.parse(rawText);
        } catch {
            const preview = rawText.trim().slice(0, 160);
            throw new Error(`The response was not valid JSON. Response starts with: ${preview}`);
        }

        if (payload && payload.error) {
            throw new Error(String(payload.error));
        }

        applyPayload(payload, source);
    } catch (error) {
        if (error && error.name === "AbortError" && requestId !== activeRequestId) {
            return;
        }

        clearData();
        setStatus(describeLoadError(error), true);
    } finally {
        if (timeoutId) {
            clearTimeout(timeoutId);
        }

        if (requestId === activeRequestId) {
            activeController = null;
        }
    }
}

function buildRanksSource() {
    const params = new URLSearchParams();
    params.set("page", String(currentPage));
    params.set("page_size", String(pageSize));
    params.set("sort", currentSort.key);
    params.set("dir", currentSort.direction);

    if (currentQuery) {
        params.set("q", currentQuery);
    }

    return `${defaultSource}?${params.toString()}`;
}

function applyPayload(payload, sourceLabel) {
    const players = normalizePlayers(payload).map((player, index) => ({
        ...player,
        _rowId: createRowId(player, index)
    }));

    const payloadPage = Number(payload?.page ?? currentPage) || 1;
    const payloadMatchingCount = Number(payload?.matching_count ?? payload?.player_count ?? players.length) || 0;
    const payloadPlayerCount = Number(payload?.player_count ?? payloadMatchingCount) || payloadMatchingCount;
    const payloadPageSize = Number(payload?.page_size ?? pageSize) || pageSize;
    const payloadTotalPages = Number(payload?.total_pages ?? 0) || Math.ceil(payloadMatchingCount / payloadPageSize) || 0;

    currentPlayers = players;
    expandedRowId = null;
    currentPage = payloadPage;
    totalPages = payloadTotalPages;
    matchingCount = payloadMatchingCount;
    totalPlayerCount = payloadPlayerCount;
    currentQuery = String(payload?.query ?? currentQuery ?? "");

    if (searchInput.value !== currentQuery) {
        searchInput.value = currentQuery;
    }

    if (payload?.sort && sortDefaults[payload.sort]) {
        currentSort.key = payload.sort;
    }

    if (payload?.direction === "asc" || payload?.direction === "desc") {
        currentSort.direction = payload.direction;
    }

    renderSortButtons();
    renderTable();
    setStatus(buildLoadedStatus(sourceLabel));
}

function buildLoadedStatus(sourceLabel) {
    const returnedCount = currentPlayers.length;
    const queryLabel = currentQuery ? ` for "${currentQuery}"` : "";
    const pageLabel = totalPages > 0 ? ` Page ${currentPage} of ${totalPages}.` : "";

    return `Loaded ${formatInteger(returnedCount)} players${queryLabel} from ${shortSourceLabel(sourceLabel)}.${pageLabel} Showing ${formatInteger(matchingCount)} matching players out of ${formatInteger(totalPlayerCount)} total. (${appVersion})`;
}

function clearData() {
    currentPlayers = [];
    expandedRowId = null;
    currentPage = 1;
    totalPages = 0;
    matchingCount = 0;
    totalPlayerCount = 0;
    renderSortButtons();
    renderTable();
}

function normalizePlayers(payload) {
    if (Array.isArray(payload)) {
        return payload;
    }

    if (payload && Array.isArray(payload.players)) {
        return payload.players;
    }

    if (payload && typeof payload === "object") {
        return [payload];
    }

    return [];
}

function renderSortButtons() {
    sortButtons.forEach((button) => {
        const indicator = button.querySelector(".sort-indicator");
        const isActive = button.dataset.sortKey === currentSort.key;

        button.classList.toggle("is-active", isActive);
        button.setAttribute("aria-sort", isActive ? (currentSort.direction === "asc" ? "ascending" : "descending") : "none");

        if (indicator) {
            indicator.textContent = isActive ? (currentSort.direction === "asc" ? "^" : "v") : "";
        }
    });
}

function renderTable() {
    if (!currentPlayers.length) {
        tableBody.innerHTML = `
            <tr>
                <td colspan="6">${matchingCount ? "No players were returned for this page." : "No players match the current search."}</td>
            </tr>
        `;
        renderPagination();
        return;
    }

    tableBody.innerHTML = currentPlayers.map((player) => renderPlayerRows(player)).join("");
    renderPagination();
}

function renderPagination() {
    if (totalPages > 0) {
        pageInfo.textContent = `Page ${currentPage} of ${totalPages}`;
    } else if (matchingCount > 0) {
        pageInfo.textContent = "Page 1 of 1";
    } else {
        pageInfo.textContent = "No pages";
    }

    prevPageButton.disabled = currentPage <= 1 || totalPages <= 1;
    nextPageButton.disabled = totalPages <= 1 || currentPage >= totalPages;
}

function renderPlayerRows(player) {
    const isExpanded = player._rowId === expandedRowId;
    const summaryMetrics = isExpanded ? renderSummaryMetrics(player) : "";
    const nestedPanels = isExpanded
        ? [
            renderCombinedVehiclePanel(player),
            renderCombinedInfantryPanel(player),
            ...standaloneNestedKeys.map((key) => renderNestedPanel(key, player[key]))
        ].filter(Boolean).join("")
        : "";

    return `
        <tr class="player-row ${isExpanded ? "is-expanded" : ""}" data-row-id="${player._rowId}">
            <td class="rank-column">${formatInteger(player.Rank)}</td>
            <td class="player-name-cell"><span class="player-name">${escapeHtml(String(player.PlayerName ?? "Unknown"))}</span></td>
            <td class="player-score score-column">${formatInteger(player.TotalScore)}</td>
            <td class="kills-column">${formatInteger(player.TotalKills)}</td>
            <td class="deaths-column">${formatInteger(player.TotalDeaths)}</td>
            <td class="kd-column">${formatDecimal(player.TotalKD, 2)}</td>
        </tr>
        ${isExpanded ? `
            <tr class="detail-row">
                <td colspan="6">
                    <section class="player-panel">
                        ${summaryMetrics}
                        <div class="nested-accordion">
                            ${nestedPanels || `<p class="nested-empty">No extended stats to show yet!</p>`}
                        </div>
                    </section>
                </td>
            </tr>
        ` : ""}
    `;
}

function renderSummaryMetrics(player) {
    const topRowCards = [
        renderKeyStatsCard(player),
        renderFactionGamesCard(player),
        renderBuildingSummaryCard(player)
    ];

    const bottomRowCards = [
        renderGroupedTopStatCard("Vehicles", [
            ["Most bought", player.VehiclesBought],
            ["Most killed", player.VehiclesKilled],
            ["Most lost", player.VehiclesLost]
        ]),
        renderGroupedTopStatCard("Characters", [
            ["Most bought", player.CharactersBought],
            ["Most killed", player.InfantryKilled]
        ])
    ].join("");

    return `
        <div class="metric-sections">
            <dl class="metric-grid metric-grid--top">
                ${topRowCards.join("")}
            </dl>
            <dl class="metric-grid metric-grid--bottom">
                ${bottomRowCards}
            </dl>
        </div>
    `;
}

function renderKeyStatsCard(player) {
    return `
        <div class="metric-card metric-card--key-stats">
            <div class="metric-key-row">
                <div class="metric-key-block">
                    <span class="metric-key-label">Points</span>
                    <span class="metric-key-value">${formatInteger(player.TotalRankPoints ?? player.RankPoints)}</span>
                </div>
                <div class="metric-key-block">
                    <span class="metric-key-label">MVP</span>
                    <span class="metric-key-value">${formatInteger(player.MVP)}</span>
                </div>
            </div>
            <div class="metric-key-games">
                <span class="metric-key-label">Games</span>
                <span class="metric-key-value">${formatInteger(player.Games)}</span>
            </div>
        </div>
    `;
}

function renderFactionGamesCard(player) {
    return `
        <div class="metric-card metric-card--summary">
            <dt>Faction games</dt>
            <div class="metric-faction-list">
                ${renderFactionGamesRow("GDI", "gdi.png", player.GDI)}
                ${renderFactionGamesRow("NOD", "nod.png", player.NOD)}
            </div>
        </div>
    `;
}

function renderFactionGamesRow(label, imageName, value) {
    const src = `${imageBasePath}/${encodeURIComponent(imageName)}`;

    return `
        <div class="metric-faction-row">
            <img class="metric-faction-icon" src="${escapeAttribute(src)}" alt="${escapeAttribute(label)}">
            <span class="metric-faction-label">${escapeHtml(label)}</span>
            <span class="metric-faction-value">${formatInteger(value)}</span>
        </div>
    `;
}

function renderMostBoughtCard(title, stats) {
    return renderTopStatCard(title, stats);
}

function renderGroupedTopStatCard(title, items) {
    return `
        <div class="metric-card metric-card--summary metric-card--paired-top">
            <dt>${escapeHtml(title)}</dt>
            <div class="metric-top-pair-grid">
                ${items.map(([label, stats]) => renderTopStatStack(label, stats)).join("")}
            </div>
        </div>
    `;
}

function renderTopStatStack(label, stats) {
    const entry = getTopStatEntry(stats);
    const imageMarkup = entry ? renderImageMarkup(entry.name) : `<div class="missing-image">No image</div>`;

    return `
        <div class="metric-top-pair-item">
            <div class="metric-summary-label">${escapeHtml(label)}</div>
            <div class="metric-top-item-image">
                ${imageMarkup}
            </div>
            <div class="metric-top-item-value">${formatInteger(entry ? entry.value : 0)}</div>
        </div>
    `;
}

function renderTopStatCard(title, stats) {
    const entry = getTopStatEntry(stats);
    const imageMarkup = entry ? renderImageMarkup(entry.name) : `<div class="missing-image">No image</div>`;

    return `
        <div class="metric-card metric-card--summary metric-card--top-item">
            <dt>${escapeHtml(title)}</dt>
            <div class="metric-top-item">
                <div class="metric-top-item-image">
                    ${imageMarkup}
                </div>
                <div class="metric-top-item-copy">
                    <div class="metric-top-item-value">${formatInteger(entry ? entry.value : 0)}</div>
                </div>
            </div>
        </div>
    `;
}

function renderBuildingSummaryCard(player) {
    const entry = getTopStatEntry(player.BuildingsKilled);
    const totalKilled = totalStatValues(player.BuildingsKilled);
    const imageMarkup = entry ? renderImageMarkup(entry.name) : `<div class="missing-image">No image</div>`;

    return `
        <div class="metric-card metric-card--summary metric-card--top-item">
            <dt>Buildings</dt>
            <div class="metric-top-item">
                <div class="metric-top-item-image">
                    ${imageMarkup}
                </div>
                <div class="metric-top-item-copy">
                    <div class="metric-summary-row">
                        <span class="metric-summary-label">Total killed</span>
                        <span class="metric-summary-value">${formatInteger(totalKilled || Number(player.BuildingKills || 0))}</span>
                    </div>
                    <div class="metric-summary-row">
                        <span class="metric-summary-label">Most killed</span>
                        <span class="metric-summary-value">${formatInteger(entry ? entry.value : 0)}</span>
                    </div>
                </div>
            </div>
        </div>
    `;
}

function totalStatValues(stats) {
    if (!stats || typeof stats !== "object") {
        return 0;
    }

    return Object.entries(stats).reduce((sum, [name, value]) => {
        if (isExcludedStatName(name)) {
            return sum;
        }

        return sum + Number(value || 0);
    }, 0);
}

function getTopStatEntry(stats) {
    if (!stats || typeof stats !== "object") {
        return null;
    }

    let best = null;

    Object.entries(stats).forEach(([name, value]) => {
        const numericValue = Number(value || 0);
        if (numericValue <= 0 || isExcludedStatName(name)) {
            return;
        }

        if (!best || numericValue > best.value || (numericValue === best.value && name.localeCompare(best.name, undefined, { numeric: true, sensitivity: "base" }) < 0)) {
            best = { name, value: numericValue };
        }
    });

    return best;
}

function renderCombinedVehiclePanel(player) {
    const entries = buildCombinedEntries(player, combinedVehicleStats, ["Bought", "Killed", "Lost"]);
    if (!entries.length) {
        return "";
    }

    return `
        <details class="nested-panel">
            <summary>
                <div class="nested-title-block">
                    <h4>Vehicle Stats</h4>
                </div>
                <span class="nested-chevron">v</span>
            </summary>
            <div class="nested-body">
                <div class="gallery-grid">
                    ${entries.map((entry) => renderCombinedStatCard(entry, ["Bought", "Killed", "Lost"])).join("")}
                </div>
            </div>
        </details>
    `;
}

function renderCombinedInfantryPanel(player) {
    const entries = buildCombinedEntries(player, combinedInfantryStats, ["Bought", "Killed"]);
    if (!entries.length) {
        return "";
    }

    return `
        <details class="nested-panel">
            <summary>
                <div class="nested-title-block">
                    <h4>Infantry Stats</h4>
                </div>
                <span class="nested-chevron">v</span>
            </summary>
            <div class="nested-body">
                <div class="gallery-grid">
                    ${entries.map((entry) => renderCombinedStatCard(entry, ["Bought", "Killed"])).join("")}
                </div>
            </div>
        </details>
    `;
}

function buildCombinedEntries(player, statConfig, labels) {
    const combined = new Map();

    statConfig.forEach(([key, label]) => {
        const stats = player[key];
        if (!stats || typeof stats !== "object") {
            return;
        }

        Object.entries(stats).forEach(([name, value]) => {
            const numericValue = Number(value ?? 0);
            if (numericValue <= 0 || isExcludedStatName(name)) {
                return;
            }

            if (!combined.has(name)) {
                const baseEntry = { name, total: 0 };
                labels.forEach((item) => {
                    baseEntry[item] = 0;
                });
                combined.set(name, baseEntry);
            }

            const entry = combined.get(name);
            entry[label] = numericValue;
            entry.total += numericValue;
        });
    });

    return Array.from(combined.values()).sort((left, right) => {
        const totalDiff = right.total - left.total;
        if (totalDiff !== 0) {
            return totalDiff;
        }

        return left.name.localeCompare(right.name, undefined, { numeric: true, sensitivity: "base" });
    });
}

function renderCombinedStatCard(entry, labels) {
    const imageMarkup = renderImageMarkup(entry.name);

    return `
        <article class="gallery-card gallery-card--combined">
            <div class="gallery-image-wrap">
                ${imageMarkup}
            </div>
            <div class="gallery-stats">
                ${labels.map((label) => `<div class="gallery-stat-row"><span class="gallery-stat-label">${label}</span><span class="gallery-stat-value">${formatInteger(entry[label])}</span></div>`).join("")}
            </div>
            <div class="gallery-name">${escapeHtml(entry.name)}</div>
        </article>
    `;
}

function renderNestedPanel(title, stats) {
    const entries = toSortedEntries(stats);
    if (!entries.length) {
        return "";
    }

    return `
        <details class="nested-panel">
            <summary>
                <div class="nested-title-block">
                    <h4>${displayPanelTitle(title)}</h4>
                </div>
                <span class="nested-chevron">v</span>
            </summary>
            <div class="nested-body">
                <div class="gallery-grid">
                    ${entries.map(([name, value]) => renderGalleryCard(name, value)).join("")}
                </div>
            </div>
        </details>
    `;
}

function renderGalleryCard(name, value) {
    const imageMarkup = renderImageMarkup(name);

    return `
        <article class="gallery-card">
            <div class="gallery-image-wrap">
                ${imageMarkup}
            </div>
            <div class="gallery-value">${formatInteger(value)}</div>
            <div class="gallery-name">${escapeHtml(name)}</div>
        </article>
    `;
}

function renderImageMarkup(name) {
    const candidates = buildImageCandidates(name);
    const initial = candidates[0] ?? "";
    const fallbackList = candidates.slice(1).join("|");

    if (!initial) {
        return `<div class="missing-image">No image</div>`;
    }

    return `<img class="gallery-image" src="${escapeAttribute(initial)}" alt="${escapeAttribute(name)}" data-fallbacks="${escapeAttribute(fallbackList)}" onerror="window.handleStatImageError(this)">`;
}

window.handleStatImageError = function handleStatImageError(img) {
    const raw = img.dataset.fallbacks ?? "";
    const fallbacks = raw ? raw.split("|").filter(Boolean) : [];

    if (fallbacks.length) {
        const [next, ...rest] = fallbacks;
        img.dataset.fallbacks = rest.join("|");
        img.src = next;
        return;
    }

    img.replaceWith(createMissingImageElement());
};

function createMissingImageElement() {
    const placeholder = document.createElement("div");
    placeholder.className = "missing-image";
    placeholder.textContent = "No image";
    return placeholder;
}

function buildImageCandidates(name) {
    const variants = new Set();
    collectImageVariants(variants, name);
    const urls = [];
    const extensions = ["webp", "png", "jpg", "jpeg"];

    Array.from(variants).forEach((item) => {
        extensions.forEach((extension) => {
            urls.push(`${imageBasePath}/${encodeURIComponent(item)}.${extension}`);
        });
    });

    return urls;
}

function collectImageVariants(set, name, depth = 0) {
    if (!name || depth > 6) {
        return;
    }

    const candidate = String(name).trim();
    if (!candidate) {
        return;
    }

    if (!set.has(candidate)) {
        set.add(candidate);
    }

    const normalized = normalizeStatName(candidate);
    if (normalized !== candidate) {
        collectImageVariants(set, normalized, depth + 1);
    }

    const stripped = stripCommonSuffixes(candidate);
    if (stripped !== candidate) {
        collectImageVariants(set, stripped, depth + 1);
    }

    const mapped = mapKnownNames(candidate);
    mapped.forEach((item) => {
        collectImageVariants(set, item, depth + 1);
    });
}

function normalizeStatName(name) {
    return name
        .replaceAll("FlameThrower", "Flamethrower")
        .replaceAll("MiniGunner", "Minigunner")
        .replaceAll("MP_nod_silo", "mp_Nod_Silo")
        .replaceAll("mp_Nod_Repair_Bay", "mp_Nod_Repair_Facility")
        .replaceAll("mp_GDI_Repair_Bay", "mp_GDI_Repair_Pad")
        .replaceAll("CnC_Stealth_Tank_Nerf", "CnC_Nod_Stealth_Tank")
        .replaceAll("CnC_Nod_Stealth_Tank_Nerf", "CnC_Nod_Stealth_Tank")
        .replaceAll("CnC_Stealth_Tank", "CnC_Nod_Stealth_Tank");
}

function stripCommonSuffixes(name) {
    let current = name;
    let previous = "";

    while (current !== previous) {
        previous = current;
        current = current
            .replace(/_ALT\d+$/i, "")
            .replace(/_(Improved|Rotatable|Good|Player|Sand|Nerf|I|II|III|IV|V|MP|rxd|RXD)$/i, "");
    }

    return current;
}

function mapKnownNames(name) {
    const mapped = [];

    if (/Repair_Bay/i.test(name)) {
        mapped.push(name.replace(/Repair_Bay/gi, "Repair_Pad"));
        mapped.push(name.replace(/Repair_Bay/gi, "Repair_Facility"));
    }

    if (/Stealth_Tank/i.test(name)) {
        mapped.push(name.replace(/_Nerf/gi, ""));
        mapped.push("CnC_Nod_Stealth_Tank");
    }

    if (/Mammoth_Tank/i.test(name)) {
        mapped.push(name.replace(/_I+$/i, ""));
        mapped.push("CnC_GDI_Mammoth_Tank");
    }

    if (/Guard_Tower/i.test(name)) {
        mapped.push(name.replace(/_I+$/i, ""));
        mapped.push("GDI_Guard_Tower");
    }

    if (/MP_nod_silo/i.test(name)) {
        mapped.push("mp_Nod_Silo");
    }

    return mapped;
}

function toSortedEntries(stats) {
    if (!stats || typeof stats !== "object") {
        return [];
    }

    return Object.entries(stats)
        .filter(([name, value]) => Number(value) > 0 && !isExcludedStatName(name))
        .sort((left, right) => {
            const valueDiff = Number(right[1]) - Number(left[1]);
            if (valueDiff !== 0) {
                return valueDiff;
            }

            return String(left[0]).localeCompare(String(right[0]), undefined, { numeric: true, sensitivity: "base" });
        });
}

function isExcludedStatName(name) {
    return String(name ?? "").trim().toLowerCase() === "mounted";
}

function createRowId(player, index) {
    const name = String(player.PlayerName ?? "player").toLowerCase().replace(/[^a-z0-9]+/g, "-");
    return `${Number(player.Rank ?? 0)}-${name}-${index}`;
}

function shortSourceLabel(source) {
    const parts = String(source ?? "").split(/[\\/]/).filter(Boolean);
    return parts.at(-1) || String(source ?? "source");
}

function setStatus(message, isError = false) {
    void message;
    void isError;
}

function describeLoadError(error) {
    if (error && error.name === "AbortError") {
        return "Loading timed out or was interrupted. If you are using ranks.php, make sure this page is running through a PHP server.";
    }

    if (location.protocol === "file:") {
        return "This page is being opened from file://. PHP will not run that way. Use a PHP web server so ranks.php can query the database.";
    }

    if (error instanceof TypeError && error.message === "Failed to fetch") {
        return "Failed to fetch data. Open this page through a PHP server so ranks.php can query SQL.";
    }

    return error.message || "The ranking data could not be loaded.";
}

function prettifyTitle(value) {
    return value.replace(/([a-z])([A-Z])/g, "$1 $2");
}

function displayPanelTitle(value) {
    if (value === "BuildingsKilled") {
        return "Buildings Destroyed";
    }

    return prettifyTitle(value);
}

function formatInteger(value) {
    return new Intl.NumberFormat("en-GB", { maximumFractionDigits: 0 }).format(Number(value ?? 0));
}

function formatDecimal(value, fractionDigits) {
    return new Intl.NumberFormat("en-GB", {
        minimumFractionDigits: fractionDigits,
        maximumFractionDigits: fractionDigits
    }).format(Number(value ?? 0));
}

function escapeHtml(value) {
    return String(value)
        .replaceAll("&", "&amp;")
        .replaceAll("<", "&lt;")
        .replaceAll(">", "&gt;")
        .replaceAll("\"", "&quot;")
        .replaceAll("'", "&#39;");
}

function escapeAttribute(value) {
    return escapeHtml(value);
}

window.addEventListener("error", (event) => {
    const message = event?.error?.message || event?.message || "Unknown script error";
    setStatus(`JavaScript error: ${message} (${appVersion})`, true);
});

window.addEventListener("unhandledrejection", (event) => {
    const reason = event?.reason;
    const message = reason?.message || String(reason || "Unknown promise rejection");
    setStatus(`Promise error: ${message} (${appVersion})`, true);
});
