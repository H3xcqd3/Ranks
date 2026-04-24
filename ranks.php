<?php
header('Content-Type: application/json; charset=utf-8');

ini_set('display_errors', 0);
error_reporting(E_ALL);

define('DB_HOST', getenv('RANKS_DB_HOST') ? getenv('RANKS_DB_HOST') : 'localhost');
define('DB_NAME', getenv('RANKS_DB_NAME') ? getenv('RANKS_DB_NAME') : 'ranksmonthly');
define('DB_USER', getenv('RANKS_DB_USER') ? getenv('RANKS_DB_USER') : 'ranksdb');
define('DB_PASS', getenv('RANKS_DB_PASS') ? getenv('RANKS_DB_PASS') : '............');
define('DEFAULT_PAGE_SIZE', 30);
define('MAX_PAGE_SIZE', 100);

function fail_json($message, $statusCode)
{
    http_response_code($statusCode);
    echo json_encode(array('error' => $message));
    exit;
}

function get_query_string($key, $defaultValue)
{
    if (!isset($_GET[$key])) {
        return $defaultValue;
    }

    return trim((string)$_GET[$key]);
}

function get_query_int($key, $defaultValue)
{
    if (!isset($_GET[$key])) {
        return $defaultValue;
    }

    return (int)$_GET[$key];
}

function escape_like_value($value)
{
    return str_replace(
        array('\\', '%', '_'),
        array('\\\\', '\\%', '\\_'),
        $value
    );
}

function get_sortable_columns()
{
    return array(
        'Rank' => 'rank_position',
        'PlayerName' => 'player_name',
        'TotalScore' => 'total_score',
        'TotalKills' => 'total_kills',
        'TotalDeaths' => 'total_deaths',
        'TotalKD' => 'total_kd',
        'MVP' => 'mvp',
        'Games' => 'games',
        'GDI' => 'gdi',
        'NOD' => 'nod'
    );
}

function build_player_record($row)
{
    $dbPlayerId = (int)$row['id'];

    return array(
        'db_id' => $dbPlayerId,
        'id' => $row['source_player_id'] !== null ? (int)$row['source_player_id'] : $dbPlayerId,
        'Rank' => (int)$row['rank_position'],
        'rank' => (int)$row['rank_position'],
        'PlayerName' => $row['player_name'],
        'TotalKills' => (int)$row['total_kills'],
        'TotalDeaths' => (int)$row['total_deaths'],
        'TotalKD' => (float)$row['total_kd'],
        'TotalScore' => (float)$row['total_score'],
        'MVP' => (int)$row['mvp'],
        'Games' => (int)$row['games'],
        'GDI' => (int)$row['gdi'],
        'NOD' => (int)$row['nod'],
        'RankPoints' => (int)$row['rank_points'],
        'TotalRankPoints' => (int)$row['rank_points'],
        'RepairPoints' => (int)$row['repair_points'],
        'BuildingKills' => (int)$row['building_kills'],
        'BuildingReps' => (int)$row['building_reps'],
        'VehicleKills' => (int)$row['vehicle_kills'],
        'VehicleReps' => (int)$row['vehicle_reps'],
        'CharactersBought' => array(),
        'VehiclesBought' => array(),
        'InfantryKilled' => array(),
        'VehiclesKilled' => array(),
        'BuildingsKilled' => array(),
        'VehiclesLost' => array(),
        'VehiclesKilled_NOD' => array(),
        'VehiclesKilled_GDI' => array(),
        'BuildingsKilled_NOD' => array(),
        'BuildingsKilled_GDI' => array()
    );
}

if (DB_NAME === 'your_database' || DB_USER === 'your_user') {
    fail_json('Database credentials are not configured in ranks.php.', 500);
}

$requestedPage = max(1, get_query_int('page', 1));
$requestedPageSize = get_query_int('page_size', DEFAULT_PAGE_SIZE);
$pageSize = min(MAX_PAGE_SIZE, max(1, $requestedPageSize));
$searchQuery = get_query_string('q', '');

$sortableColumns = get_sortable_columns();
$requestedSort = get_query_string('sort', 'Rank');
$sortKey = isset($sortableColumns[$requestedSort]) ? $requestedSort : 'Rank';
$sortColumn = $sortableColumns[$sortKey];

$requestedDirection = strtolower(get_query_string('dir', 'asc'));
$direction = $requestedDirection === 'desc' ? 'DESC' : 'ASC';
$responseDirection = $direction === 'DESC' ? 'desc' : 'asc';

try {
    $pdo = new PDO(
        'mysql:host=' . DB_HOST . ';dbname=' . DB_NAME . ';charset=utf8mb4',
        DB_USER,
        DB_PASS,
        array(PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION)
    );

    $metaStmt = $pdo->query(
        'SELECT `source_last_update`, `player_count`, `imported_at`
         FROM `rank_snapshot_meta`
         WHERE `id` = 1
         LIMIT 1'
    );
    $meta = $metaStmt->fetch(PDO::FETCH_ASSOC);

    $whereSql = '';
    $searchPattern = null;
    if ($searchQuery !== '') {
        $whereSql = ' WHERE `player_name` LIKE :search ESCAPE \'\\\\\'';
        $searchPattern = '%' . escape_like_value($searchQuery) . '%';
    }

    $countSql = 'SELECT COUNT(*) FROM `players`' . $whereSql;
    $countStmt = $pdo->prepare($countSql);
    if ($searchPattern !== null) {
        $countStmt->bindValue(':search', $searchPattern, PDO::PARAM_STR);
    }
    $countStmt->execute();
    $matchingCount = (int)$countStmt->fetchColumn();

    $totalPages = $matchingCount > 0 ? (int)ceil($matchingCount / $pageSize) : 0;
    $page = $matchingCount > 0 ? min($requestedPage, $totalPages) : 1;
    $offset = ($page - 1) * $pageSize;

    $playerSql =
        'SELECT
            `id`,
            `source_player_id`,
            `rank_position`,
            `player_name`,
            `total_kills`,
            `total_deaths`,
            `total_kd`,
            `total_score`,
            `mvp`,
            `games`,
            `gdi`,
            `nod`,
            `rank_points`,
            `repair_points`,
            `building_kills`,
            `building_reps`,
            `vehicle_kills`,
            `vehicle_reps`
         FROM `players`' .
        $whereSql .
        ' ORDER BY `' . $sortColumn . '` ' . $direction . ', `rank_position` ASC, `player_name` ASC, `id` ASC
          LIMIT :limit OFFSET :offset';

    $playerStmt = $pdo->prepare($playerSql);
    if ($searchPattern !== null) {
        $playerStmt->bindValue(':search', $searchPattern, PDO::PARAM_STR);
    }
    $playerStmt->bindValue(':limit', $pageSize, PDO::PARAM_INT);
    $playerStmt->bindValue(':offset', $offset, PDO::PARAM_INT);
    $playerStmt->execute();

    $players = array();
    $playerIndex = array();
    $pagePlayerIds = array();

    while ($row = $playerStmt->fetch(PDO::FETCH_ASSOC)) {
        $playerRecord = build_player_record($row);
        $dbPlayerId = $playerRecord['db_id'];

        $players[] = $playerRecord;
        $playerIndex[$dbPlayerId] = count($players) - 1;
        $pagePlayerIds[] = $dbPlayerId;
    }

    if (!empty($pagePlayerIds)) {
        $placeholders = array();
        $breakdownParams = array();

        foreach ($pagePlayerIds as $index => $playerId) {
            $placeholder = ':player_id_' . $index;
            $placeholders[] = $placeholder;
            $breakdownParams[$placeholder] = $playerId;
        }

        $breakdownSql =
            'SELECT `player_id`, `category`, `stat_key`, `stat_value`
             FROM `player_breakdown_stats`
             WHERE `player_id` IN (' . implode(', ', $placeholders) . ')
             ORDER BY `player_id` ASC, `category` ASC, `stat_value` DESC, `stat_key` ASC';

        $breakdownStmt = $pdo->prepare($breakdownSql);
        foreach ($breakdownParams as $placeholder => $playerId) {
            $breakdownStmt->bindValue($placeholder, $playerId, PDO::PARAM_INT);
        }
        $breakdownStmt->execute();

        while ($row = $breakdownStmt->fetch(PDO::FETCH_ASSOC)) {
            $playerId = (int)$row['player_id'];
            if (!isset($playerIndex[$playerId])) {
                continue;
            }

            $playerPosition = $playerIndex[$playerId];
            $category = $row['category'];
            if (!isset($players[$playerPosition][$category])) {
                $players[$playerPosition][$category] = array();
            }

            $statValue = (int)$row['stat_value'];
            $statKey = $row['stat_key'];

            $players[$playerPosition][$category][$statKey] = $statValue;

            if ($category === 'VehiclesKilled_NOD' || $category === 'VehiclesKilled_GDI') {
                if (!isset($players[$playerPosition]['VehiclesKilled'][$statKey])) {
                    $players[$playerPosition]['VehiclesKilled'][$statKey] = 0;
                }

                $players[$playerPosition]['VehiclesKilled'][$statKey] += $statValue;
            }

            if ($category === 'BuildingsKilled_NOD' || $category === 'BuildingsKilled_GDI') {
                if (!isset($players[$playerPosition]['BuildingsKilled'][$statKey])) {
                    $players[$playerPosition]['BuildingsKilled'][$statKey] = 0;
                }

                $players[$playerPosition]['BuildingsKilled'][$statKey] += $statValue;
            }
        }
    }

    foreach ($players as &$player) {
        unset($player['db_id']);
    }
    unset($player);

    echo json_encode(
        array(
            'last_update' => $meta && isset($meta['source_last_update']) ? $meta['source_last_update'] : null,
            'player_count' => $meta && isset($meta['player_count']) ? (int)$meta['player_count'] : $matchingCount,
            'matching_count' => $matchingCount,
            'imported_at' => $meta && isset($meta['imported_at']) ? $meta['imported_at'] : null,
            'page' => $page,
            'page_size' => $pageSize,
            'total_pages' => $totalPages,
            'sort' => $sortKey,
            'direction' => $responseDirection,
            'query' => $searchQuery,
            'players' => $players
        ),
        JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES
    );
} catch (PDOException $e) {
    fail_json('Database query failed: ' . $e->getMessage(), 500);
} catch (Exception $e) {
    fail_json('Unexpected error: ' . $e->getMessage(), 500);
}
