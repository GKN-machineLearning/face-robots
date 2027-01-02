// Core game flow: arenas, robots, editing, inventory, objectives, main tick.
#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>

namespace fr {

Game::Game() {
    long long t = (long long)std::time(nullptr);
    fxRng.seed = (double)((t * 7919 + 104729) % 233280);
}

std::string Game::worldLabel() const {
    return "World " + std::to_string(origSeed) + "  Arena " + std::to_string(curSeed);
}

std::string Game::defaultMessage() const { return "World " + std::to_string(origSeed); }

void Game::setMessage(const std::string& m, const std::string& color, int ticks) {
    message = m;
    messageColor = color;
    messageTimer = ticks;
}

std::string Game::objectiveText(const std::string& key) const {
    if (key == "killEnemy") return "Demolish Enemybot";
    if (key == "killThief") return "Kill the thief";
    if (key == "arenaSprint") return "ARENA SPRINT!";
    if (key == "motor") return "Get and use a motor";
    if (key == "ladder") return "Get and use a ladder";
    if (key == "invisible") return "Get and use the smoke";
    if (key == "starfish") return "Kill a starfish and use its spring";
    return key;
}

void Game::newGame(const GameOptions& opt) {
    noEnemyMode = opt.noEnemy;
    difficulty = opt.difficulty;
    if (opt.worldSeed >= 0) origSeed = opt.worldSeed;
    else origSeed = (long long)(std::time(nullptr) * 7 + 1301) % 10000;

    Rng init;
    init.seed = (double)origSeed;
    startGlobalSeed = init.seededRandomDouble(0, 1);
    globalSeed = startGlobalSeed;
    startSeed = init.seededRandom(1000000, 2000000);
    curSeed = startSeed;

    nearWorld.clear();
    farWorld.clear();
    gameGrid.clear();
    numPiecesX = numPiecesY = 0;
    collectableCount = 0;
    garbage.clear();
    enemyExists = false;
    pendingEnemyKill = pendingPlayerRestart = false;
    enemyRespawnIn = 0;
    gameTime = 0.0;
    ticks = 0;
    paused = false;
    testMode = false;

    getNearLandscape(startSeed);
    land = &nearWorld[startSeed];
    rebuildGameGrid();
    addPlayer();
    currentObjective = "killEnemy";
    objectiveDone = false;
    objectiveStart = 0.0;
    objectiveDoneTime = 0.0;
    objectiveSchedule = -1;
    objMarkerActive = false;
    if (!noEnemyMode) spawnEnemy();
    setMessage("World " + std::to_string(origSeed), "green", 20);
}

Landscape* Game::getNearLandscape(long long seed, bool hasReturn, long long returnSeed,
                                  double returnGlobalSeed, int backStairIndex) {
    auto it = nearWorld.find(seed);
    if (it != nearWorld.end()) return &it->second;
    Landscape L = buildLandscape(seed, globalSeed, startSeed, startGlobalSeed, hasReturn,
                                 returnSeed, returnGlobalSeed, {}, backStairIndex);
    return &nearWorld.emplace(seed, std::move(L)).first->second;
}

void Game::recordChanged(Block* obstacle) {
    if (!land) return;
    for (auto& c : land->changedBlocks) {
        if (c[0] == obstacle->x && c[1] == obstacle->y) {
            c[2] = obstacle->resistance;
            return;
        }
    }
    land->changedBlocks.push_back({obstacle->x, obstacle->y, obstacle->resistance});
}

void Game::rebuildGameGrid() {
    if (!land) return;
    numPiecesX = land->width();
    numPiecesY = land->height();
    gameGrid.assign(numPiecesX, std::vector<Block*>(numPiecesY, nullptr));
    collectableCount = 0;
    std::map<std::pair<int, int>, int> chg;
    for (auto& c : land->changedBlocks) chg[{c[0], c[1]}] = c[2];
    for (int x = 0; x < numPiecesX; x++) {
        for (int y = 0; y < numPiecesY; y++) {
            if (land->map[x][y] == 1) continue;
            int res = OBSTACLE_RESISTANCE;
            auto it = chg.find({x, y});
            if (it != chg.end()) res = it->second;
            if (res <= 0) continue; // destroyed obstacles become floor
            Block* o = makeBlock("obstacle", nullptr, x, y);
            o->resistance = res;
            o->origStrength = OBSTACLE_RESISTANCE;
            o->oldStrength = res;
            gameGrid[x][y] = o;
        }
    }
}

void Game::enterArena(Landscape* L, bool spawnNewEnemy) {
    land = L;
    rebuildGameGrid();
    enemy = Robot();
    enemyExists = false;
    enemyRespawnIn = 0;
    if (spawnNewEnemy && !noEnemyMode) spawnEnemy();
}

// Number of stone cells from the entry edge (low or high end of the axis) to the first floor
// cell along one line across the robot's body.
static int entryLineDepth(const Landscape& L, bool horizontalMove, bool fromHigh, int along) {
    if (horizontalMove) {
        int W = L.width();
        for (int k = 0; k < W; k++) {
            int x = fromHigh ? W - 1 - k : k;
            if (L.cell(x, along) == 1) return k;
        }
        return W;
    }
    int H = L.height();
    for (int k = 0; k < H; k++) {
        int y = fromHigh ? H - 1 - k : k;
        if (L.cell(along, y) == 1) return k;
    }
    return H;
}

// Stone thickness of the wall strip the robot must enter through at entry coordinate c.
static int entryWallDepth(const Landscape& L, bool horizontalMove, bool fromHigh, int c, int sizeAlong) {
    int depth = 0;
    for (int t = 0; t < sizeAlong; t++)
        depth = std::max(depth, entryLineDepth(L, horizontalMove, fromHigh, c + t));
    return depth;
}

int Game::findEntryCoord(Landscape& L, bool horizontalMove, bool fromHigh, int guess, int sizeAlong) {
    int maxCoord = (horizontalMove ? L.height() : L.width()) - sizeAlong;
    if (maxCoord < 0) maxCoord = 0;
    guess = std::max(0, std::min(guess, maxCoord));
    // Pick the entry line with the thinnest wall strip, nearest to the proportional guess.
    int bestC = guess, bestDepth = -1, bestOff = 0;
    for (int c = 0; c <= maxCoord; c++) {
        int depth = entryWallDepth(L, horizontalMove, fromHigh, c, sizeAlong);
        int off = std::abs(c - guess);
        if (bestDepth < 0 || depth < bestDepth || (depth == bestDepth && off < bestOff)) {
            bestDepth = depth;
            bestOff = off;
            bestC = c;
        }
    }
    return bestC;
}

void Game::leaveArena(int dirX, int dirY, bool viaLadder, int ladderX, int ladderY) {
    if (!land) return;
    updateGrid(player, true);
    if (enemyExists) {
        // Old enemy blocks are left on the old grid; just forget them.
        enemy = Robot();
        enemyExists = false;
    }
    int oldH = numPiecesY, oldW = numPiecesX;
    int oldAbsAlong = (dirX != 0) ? (player.myY + player.minY) : (player.myX + player.minX);
    int keptMovX = player.movX, keptMovY = player.movY;
    long long newSeed;
    if (dirX == 1) newSeed = curSeed + SEED_JUMP_X;
    else if (dirX == -1) newSeed = curSeed - SEED_JUMP_X;
    else if (dirY == 1) newSeed = curSeed + SEED_JUMP_Y;
    else newSeed = curSeed - SEED_JUMP_Y;

    Landscape* L = getNearLandscape(newSeed);
    curSeed = newSeed;
    enterArena(L, true);

    // Entry line along the side (perpendicular to travel). The ladder flip below does not change
    // this axis.
    int entryRow = 0, entryCol = 0;
    if (dirX == 1) {
        int guess = (int)std::lround(oldAbsAlong * (double)L->height() / std::max(1, oldH));
        entryRow = findEntryCoord(*L, true, false, guess, player.maxY - player.minY + 1);
    } else if (dirX == -1) {
        int guess = (int)std::lround(oldAbsAlong * (double)L->height() / std::max(1, oldH));
        entryRow = findEntryCoord(*L, true, true, guess, player.maxY - player.minY + 1);
    } else if (dirY == 1) {
        int guess = (int)std::lround(oldAbsAlong * (double)L->width() / std::max(1, oldW));
        entryCol = findEntryCoord(*L, false, false, guess, player.maxX - player.minX + 1);
    } else {
        int guess = (int)std::lround(oldAbsAlong * (double)L->width() / std::max(1, oldW));
        entryCol = findEntryCoord(*L, false, true, guess, player.maxX - player.minX + 1);
    }

    // Heart center of the pose just outside the entry edge (before any flip).
    float fromHeartX = 0.0f, fromHeartY = 0.0f;
    bool haveFromHeart = false;
    if (viaLadder) {
        haveFromHeart = true;
        if (dirX == 1) {
            fromHeartX = -player.maxX - 1 + player.heartX + 0.5f;
            fromHeartY = entryRow - player.minY + player.heartY + 0.5f;
        } else if (dirX == -1) {
            fromHeartX = numPiecesX - player.minX + player.heartX + 0.5f;
            fromHeartY = entryRow - player.minY + player.heartY + 0.5f;
        } else if (dirY == 1) {
            fromHeartX = entryCol - player.minX + player.heartX + 0.5f;
            fromHeartY = -player.maxY - 1 + player.heartY + 0.5f;
        } else {
            fromHeartX = entryCol - player.minX + player.heartX + 0.5f;
            fromHeartY = numPiecesY - player.minY + player.heartY + 0.5f;
        }
        // A ladder carries the robot into the new arena with the same flip as a climb over a
        // wall: mirror the grid and facing across the travel axis. The ladder cell moves with
        // the flip.
        flipRobot(player, dirX, dirY);
        if (dirX != 0) ladderX = player.gridSize - 1 - ladderX;
        if (dirY != 0) ladderY = player.gridSize - 1 - ladderY;
    }

    if (dirX == 1) {
        player.myY = entryRow - player.minY;
        player.myX = -player.maxX - 1;
    } else if (dirX == -1) {
        player.myY = entryRow - player.minY;
        player.myX = numPiecesX - player.minX;
    } else if (dirY == 1) {
        player.myX = entryCol - player.minX;
        player.myY = -player.maxY - 1;
    } else {
        player.myX = entryCol - player.minX;
        player.myY = numPiecesY - player.minY;
    }
    // Walking into a new arena: open a passage through the wall strip at the entry line so the
    // robot can always walk in (thick borders otherwise leave it stuck outside the arena). Clear
    // at least until the heart is inside the arena.
    if (!viaLadder && L) {
        bool horizontal = dirX != 0;
        bool fromHigh = (dirX < 0 || dirY < 0);
        int sizeAlong = horizontal ? (player.maxY - player.minY + 1) : (player.maxX - player.minX + 1);
        int entryCoord = horizontal ? (player.myY + player.minY) : (player.myX + player.minX);
        int heartAlong = horizontal ? player.heartX : player.heartY;
        int minAlong = horizontal ? player.minX : player.minY;
        int maxAlong = horizontal ? player.maxX : player.maxY;
        int heartDepth = (fromHigh ? (heartAlong - minAlong) : (maxAlong - heartAlong)) + 1;
        int depth = std::max(entryWallDepth(*L, horizontal, fromHigh, entryCoord, sizeAlong), heartDepth);
        for (int k = 0; k < depth; k++) {
            for (int t = 0; t < sizeAlong; t++) {
                int x, y;
                if (horizontal) {
                    x = fromHigh ? numPiecesX - 1 - k : k;
                    y = entryCoord + t;
                } else {
                    x = entryCoord + t;
                    y = fromHigh ? numPiecesY - 1 - k : k;
                }
                if (!inArena(x, y) || L->map[x][y] == 1) continue;
                L->map[x][y] = 1;
                Block* b = gameGrid[x][y];
                if (b && b->owner == nullptr && !b->collectable) {
                    b->destroyed = true;
                    garbage.push_back(b);
                    gameGrid[x][y] = nullptr;
                }
            }
        }
    }
    // A ladder carries the robot into the new arena: it flips over the edge (done above) and
    // lands a random few squares inside, past the edge it came in from.
    if (viaLadder) {
        int in = player.gridSize + (int)fxRng.seededRandom(2, 10);
        if (dirX == 1) {
            player.myX = in - ladderX;
            player.myX = std::max(-player.minX, std::min(player.myX, numPiecesX - 1 - player.maxX));
        } else if (dirX == -1) {
            player.myX = (numPiecesX - 1 - in) - ladderX;
            player.myX = std::max(-player.minX, std::min(player.myX, numPiecesX - 1 - player.maxX));
        } else if (dirY == 1) {
            player.myY = in - ladderY;
            player.myY = std::max(-player.minY, std::min(player.myY, numPiecesY - 1 - player.maxY));
        } else {
            player.myY = (numPiecesY - 1 - in) - ladderY;
            player.myY = std::max(-player.minY, std::min(player.myY, numPiecesY - 1 - player.maxY));
        }
    }
    player.justArrived = true;
    // Keep moving in the same direction (as the browser game does). Walking off an edge
    // arrives just outside the new arena and the next step bashes through its first wall.
    player.movX = keptMovX;
    player.movY = keptMovY;
    player.hasWillMove = false;
    player.willRotate = 0;
    if (viaLadder) extractFromOverlap(player, 20);
    updateGrid(player, false);
    if (viaLadder && haveFromHeart) {
        ClimbAnim ca;
        ca.owner = &player;
        ca.dirX = dirX;
        ca.dirY = dirY;
        ca.blocked = false;
        ca.fromHeartX = fromHeartX;
        ca.fromHeartY = fromHeartY;
        ca.seq = ++climbSeq;
        climbAnims.push_back(ca);
    }
    setupWeapons(player);
    updateSpeed(player);

    currentObjective = land->obj;
    objectiveDone = false;
    objectiveStart = gameTime;
    objMarkerActive = true;
    objectiveSchedule = -1;
    setMessage("World " + std::to_string(origSeed), "green", 14);
}

void Game::descendStairs() {
    willGoDownStairs = false;
    if (!player.stairsHere || !land) return;
    Stair st = *player.stairsHere;
    int stairIdx = 0;
    for (size_t i = 0; i < land->stairs.size(); i++)
        if (&land->stairs[i] == player.stairsHere) stairIdx = (int)i;

    updateGrid(player, true);
    if (enemyExists) {
        enemy = Robot();
        enemyExists = false;
    }

    Landscape* dest = nullptr;
    auto itN = nearWorld.find(st.destSeed);
    if (itN != nearWorld.end() && itN->second.globalSeed == st.destGlobalSeed) dest = &itN->second;
    if (!dest) {
        auto itF = farWorld.find(st.destSeed);
        if (itF != farWorld.end()) dest = &itF->second;
    }
    if (!dest) {
        Landscape L = buildLandscape(st.destSeed, st.destGlobalSeed, startSeed, startGlobalSeed, true,
                                     land->seed, land->globalSeed, {}, stairIdx);
        dest = &farWorld.emplace(st.destSeed, std::move(L)).first->second;
    }

    globalSeed = dest->globalSeed;
    curSeed = dest->seed;
    enterArena(dest, true);

    if (!dest->stairs.empty()) {
        int dsi = std::max(0, std::min(st.destStairIndex, (int)dest->stairs.size() - 1));
        const Stair& ds = dest->stairs[dsi];
        player.myX = ds.x + 1 - (player.maxX - player.minX + 1) / 2 - player.minX;
        player.myY = ds.y + 1 - (player.maxY - player.minY + 1) / 2 - player.minY;
        int guard = 0;
        while (extractFromOverlap(player, 20) && guard++ < 5) {
            // try again from a slightly different spot
            player.myX -= 1;
            player.myY -= 1;
        }
        stairArrival.x = (float)(ds.x + 1);
        stairArrival.y = (float)(ds.y + 1);
        stairArrival.seq = ++stairSeq;
    }
    player.movX = 0;
    player.movY = 0;
    player.hasWillMove = false;
    player.stairsHere = nullptr;
    updateGrid(player, false);
    setupWeapons(player);
    updateSpeed(player);

    currentObjective = land->obj;
    objectiveDone = false;
    objectiveStart = gameTime;
    objMarkerActive = true;
    objectiveSchedule = -1;
    setMessage("Down the portal! World " + std::to_string(origSeed), "cyan", 14);
}

void Game::spawnEnemy() {
    if (noEnemyMode || !land || land->enemyXs.empty()) return;
    enemy = Robot();
    enemy.kind = "enemy";
    enemy.isEnemy = true;
    enemy.alive = true;
    enemy.dead = false;
    enemy.born = true;
    enemy.readyToMove = true;
    enemy.heartX = land->enemyGridHeartX;
    enemy.heartY = land->enemyGridHeartY;
    int size = (int)land->enemyGrid.size();
    if (size <= 0) return;
    enemy.gridSize = size;
    enemy.grid.assign(size, std::vector<Block*>(size, nullptr));
    for (int x = 0; x < size; x++) {
        for (int y = 0; y < size; y++) {
            if (x >= (int)land->enemyGrid.size() || y >= (int)land->enemyGrid[x].size()) continue;
            const std::string& type = land->enemyGrid[x][y];
            if (type.empty()) continue;
            Block* b = makeBlock(type, &enemy, x, y);
            enemy.grid[x][y] = b;
            if (b->heart) {
                enemy.heart = b;
                enemy.heartX = x;
                enemy.heartY = y;
            }
            enemy.totalNumBlocks++;
        }
    }

    size_t which = 0;
    if (land->enemyXs.size() > 1)
        which = (size_t)fxRng.seededRandom(0, (double)land->enemyXs.size() - 1) % land->enemyXs.size();
    int ex = land->enemyXs[which], ey = land->enemyYs[which];
    enemy.myX = ex + 2 - enemy.gridSize / 2;
    enemy.myY = ey + 2 - enemy.gridSize / 2;
    recomputeBounds(enemy);
    calculatePoints(enemy);
    shrink(enemy);
    extractFromOverlap(enemy, 20);
    setupWeapons(enemy);
    updateSpeed(enemy);
    enemyExists = true;
    updateGrid(enemy, false);
}

// ---------------------------------------------------------------------------
// Thief robot (port of robots/thief.js, simplified AI)
// ---------------------------------------------------------------------------
void Game::makeThief(Robot& R) {
    R = Robot();
    R.kind = "thief";
    R.isEnemy = true;
    R.isThief = true;
    R.alive = true;
    R.born = true;
    R.readyToMove = true;
    R.gridSize = 5;
    R.grid.assign(5, std::vector<Block*>(5, nullptr));
    R.thiefPrefSpecial = std::max(1.0, std::round(fxRng.maybe(5, 15)));
    R.thiefPrefKnife = std::min(5.0, R.thiefPrefSpecial - 1.0);
    if (R.thiefPrefKnife < 1.0) R.thiefPrefKnife = 1.0;

    if (fxRng.maybe(0, 1) < 0.2) {
        // Small thief: one column with one or two knives and maybe a fan.
        bool addFan = fxRng.maybe(0, 1) > 0.1;
        int trunkLength = (int)std::lround(fxRng.maybe(1, 3));
        int totalLength = trunkLength + 1 + (addFan ? 1 : 0);
        int centerX = totalLength / 2;
        addPiece(R, centerX, 0, "knife");
        int facePos = (int)std::lround(fxRng.maybe(1, trunkLength));
        for (int i = 0; i < trunkLength; i++)
            addPiece(R, centerX, i + 1, (i + 1 == facePos) ? "heart" : "wall");
        if (addFan) addPiece(R, centerX, trunkLength + 1, "fan");
        R.heartX = centerX;
        R.heartY = facePos;
    } else {
        // Bigger thief: rows of knives, walls, heart, walls and fans at the back.
        int numFans;
        if (fxRng.maybe(0, 1) < 0.1) numFans = 1;
        else if (fxRng.maybe(0, 1) < 0.5) numFans = 3;
        else numFans = 2;
        int width = (numFans == 3) ? (int)std::lround(fxRng.maybe(3, 4)) : (int)std::lround(fxRng.maybe(2, 4));
        width = std::max(2, std::min(4, width));
        for (int x = 0; x < width; x++) addPiece(R, x, 0, "knife");
        for (int x = 0; x < width; x++) addPiece(R, x, 1, "wall");
        for (int x = 0; x < width; x++) addPiece(R, x, 2, x == 1 ? "heart" : "wall");
        for (int x = 0; x < width; x++) addPiece(R, x, 3, "wall");
        for (int x = 0; x < numFans; x++) addPiece(R, x, 4, "fan");
        R.heartX = 1;
        R.heartY = 2;
    }
    recomputeBounds(R);
    calculatePoints(R);
    shrink(R);
    setupWeapons(R);
    updateSpeed(R);
}

void Game::spawnThief() {
    if (noEnemyMode || !land) return;
    makeThief(enemy);
    Robot& T = enemy;

    // Enter from the edge nearest to a collectable (or any edge if there is none).
    int bestX = -1, bestY = -1, bestDis = 1 << 30;
    for (int x = 0; x < numPiecesX; x++) {
        for (int y = 0; y < numPiecesY; y++) {
            Block* b = gameGrid[x][y];
            if (!b || !b->collectable || b->destroyed) continue;
            int dis = std::min(std::min(x, numPiecesX - 1 - x), std::min(y, numPiecesY - 1 - y));
            if (dis < bestDis) {
                bestDis = dis;
                bestX = x;
                bestY = y;
            }
        }
    }
    int side = (int)fxRng.seededRandom(0, 3);
    int tx = bestX >= 0 ? bestX : numPiecesX / 2;
    int ty = bestY >= 0 ? bestY : numPiecesY / 2;
    if (bestX >= 0) {
        int dL = bestX, dR = numPiecesX - 1 - bestX, dT = bestY, dB = numPiecesY - 1 - bestY;
        int mn = std::min(std::min(dL, dR), std::min(dT, dB));
        if (mn == dL) side = 0;
        else if (mn == dR) side = 1;
        else if (mn == dT) side = 2;
        else side = 3;
    }
    int loX = 2 - T.minX, hiX = numPiecesX - 3 - T.maxX;
    int loY = 2 - T.minY, hiY = numPiecesY - 3 - T.maxY;
    if (side == 0) { T.myX = loX; T.myY = ty - T.heartY; }
    else if (side == 1) { T.myX = hiX; T.myY = ty - T.heartY; }
    else if (side == 2) { T.myY = loY; T.myX = tx - T.heartX; }
    else { T.myY = hiY; T.myX = tx - T.heartX; }
    T.myX = std::max(loX, std::min(T.myX, hiX));
    T.myY = std::max(loY, std::min(T.myY, hiY));
    extractFromOverlap(T, 30);
    T.myX = std::max(loX, std::min(T.myX, hiX));
    T.myY = std::max(loY, std::min(T.myY, hiY));
    extractFromOverlap(T, 30);
    updateGrid(T, false);
    setupWeapons(T);
    updateSpeed(T);
    enemyExists = true;
    setMessage("Thiefbot has appeared!", "yellow", 12);
}

void Game::thiefPickTarget(Robot& T) {
    int cx = T.myX + T.heartX, cy = T.myY + T.heartY;
    Block* best = nullptr;
    double minDis = 1e18;
    for (int x = 0; x < numPiecesX; x++) {
        for (int y = 0; y < numPiecesY; y++) {
            Block* b = gameGrid[x][y];
            if (!b || !b->collectable || b->destroyed) continue;
            double dis = std::abs(x - cx) + std::abs(y - cy);
            if (b->isSpecial) dis /= T.thiefPrefSpecial;
            else if (b->type == "knife") dis /= T.thiefPrefKnife;
            if (dis < minDis) {
                minDis = dis;
                best = b;
            }
        }
    }
    if (best && !T.aiGoingHome) {
        if (T.aiTargetX != best->x || T.aiTargetY != best->y) {
            T.aiBestDist = 1 << 30;
            T.aiStuckTicks = 0;
        }
        T.aiTargetX = best->x;
        T.aiTargetY = best->y;
        T.aiHasTarget = true;
        return;
    }
    // No collectables left (or gave up): run for the nearest edge and leave the arena.
    int disRight = numPiecesX - (T.myX + T.maxX);
    int disLeft = T.myX + T.minX;
    int disBottom = numPiecesY - (T.myY + T.maxY);
    int disTop = T.myY + T.minY;
    int gs = T.gridSize;
    if (std::min(disTop, disBottom) < std::min(disLeft, disRight)) {
        T.aiTargetX = T.myX + gs / 2;
        T.aiTargetY = (disTop < disBottom) ? (T.myY - 2) : (T.myY + gs + 2);
    } else {
        T.aiTargetX = (disLeft < disRight) ? (T.myX - 2) : (T.myX + gs + 2);
        T.aiTargetY = T.myY + gs / 2;
    }
    T.aiHasTarget = true;
}

void Game::thiefThink(Robot& T) {
    if (!T.alive || T.dead || !land) return;
    // With nothing left to steal the thief runs home; once it reaches the arena edge it is gone.
    if (collectableCount == 0 || T.aiGoingHome) {
        T.aiGoingHome = true;
        int cx0 = T.myX + T.minX, cx1 = T.myX + T.maxX;
        int cy0 = T.myY + T.minY, cy1 = T.myY + T.maxY;
        if (cx0 <= 2 || cx1 >= numPiecesX - 3 || cy0 <= 2 || cy1 >= numPiecesY - 3) {
            updateGrid(T, true);
            killRobot(T, false);
            return;
        }
    }
    T.aiThink++;
    if (!T.aiHasTarget || T.aiThink % 15 == 0) thiefPickTarget(T);
    int cx = T.myX + T.heartX, cy = T.myY + T.heartY;
    // When it cannot get closer for a while (blocked by a wall or in a dead end), give up and run home.
    if (!T.aiGoingHome) {
        int dist = std::abs(T.aiTargetX - cx) + std::abs(T.aiTargetY - cy);
        if (dist < T.aiBestDist) {
            T.aiBestDist = dist;
            T.aiStuckTicks = 0;
        } else if (++T.aiStuckTicks > 60) {
            T.aiGoingHome = true;
            T.aiHasTarget = false;
            T.aiStuckTicks = 0;
            thiefPickTarget(T);
        }
    }
    int dx = T.aiTargetX - cx, dy = T.aiTargetY - cy;
    int desX = 0, desY = 0;
    if (std::abs(dx) >= std::abs(dy)) desX = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
    if (desX == 0) desY = dy >= 0 ? 1 : -1;

    if (T.aiStrafeTicks > 0) {
        T.aiStrafeTicks--;
        desX = T.aiStrafeX;
        desY = T.aiStrafeY;
    } else if (T.blocked || T.blockedByLandscape) {
        // Blocked last turn: sidestep to a free side for a few turns.
        auto freeAhead = [&](int mx, int my) {
            int ax = T.myX + T.heartX + mx * ((T.maxX - T.minX) / 2 + 2);
            int ay = T.myY + T.heartY + my * ((T.maxY - T.minY) / 2 + 2);
            if (!inArena(ax, ay)) return false;
            Block* c = gameGrid[ax][ay];
            return c == nullptr || c->owner == &T || c->collectable;
        };
        int px = -desY, py = desX;
        if (px == 0 && py == 0) { px = 1; py = 0; }
        bool okP = freeAhead(px, py), okN = freeAhead(-px, -py);
        int sx, sy;
        if (okP && !okN) { sx = px; sy = py; }
        else if (okN && !okP) { sx = -px; sy = -py; }
        else if (okP && okN) {
            bool flip = (T.aiThink / 15) % 2 == 1;
            sx = flip ? -px : px;
            sy = flip ? -py : py;
        } else if (freeAhead(-desX, -desY)) {
            sx = -desX;
            sy = -desY;
        } else {
            sx = px;
            sy = py;
        }
        T.aiStrafeX = sx;
        T.aiStrafeY = sy;
        T.aiStrafeTicks = 4;
        desX = sx;
        desY = sy;
    }

    // The thief moves in every direction without turning (its body is a simple block).
    T.hasWillMove = true;
    T.willMoveX = desX;
    T.willMoveY = desY;
}

void Game::thiefTakeBlock(Robot& R, Block* c) {
    if (!c || c->destroyed) return;
    int ax = c->x, ay = c->y;
    std::string type = c->type;
    if (inArena(ax, ay) && gameGrid[ax][ay] == c) gameGrid[ax][ay] = nullptr;
    c->destroyed = true;
    garbage.push_back(c);
    collectableCount = std::max(0, collectableCount - 1);
    R.aiHasTarget = false;
    setMessage("The thief grabbed a " + type + "!", "yellow", 8);
}

// ---------------------------------------------------------------------------
// Robot construction helpers
// ---------------------------------------------------------------------------

bool Game::occupied(Robot& R, int x, int y) const {
    if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) return false;
    return R.grid[x][y] != nullptr;
}

void Game::recomputeBounds(Robot& R) {
    R.minX = 0;
    R.maxX = 0;
    R.minY = 0;
    R.maxY = 0;
    bool any = false;
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            if (!any) {
                R.minX = R.maxX = x;
                R.minY = R.maxY = y;
                any = true;
            } else {
                R.minX = std::min(R.minX, x);
                R.maxX = std::max(R.maxX, x);
                R.minY = std::min(R.minY, y);
                R.maxY = std::max(R.maxY, y);
            }
        }
    }
}

Block* Game::addPiece(Robot& R, int x, int y, const std::string& type, int quantity) {
    // Grow the square grid if the new piece does not fit.
    int left = x < 0 ? -x : 0;
    int top = y < 0 ? -y : 0;
    int right = x >= R.gridSize ? x - R.gridSize + 1 : 0;
    int bottom = y >= R.gridSize ? y - R.gridSize + 1 : 0;
    if (left || top || right || bottom) {
        int newSize = std::max(R.gridSize + left + right, R.gridSize + top + bottom);
        if (newSize < 1) newSize = 1;
        std::vector<std::vector<Block*>> ng(newSize, std::vector<Block*>(newSize, nullptr));
        for (int gx = 0; gx < R.gridSize; gx++) {
            for (int gy = 0; gy < R.gridSize; gy++) {
                Block* b = R.grid[gx][gy];
                if (!b) continue;
                b->x += left;
                b->y += top;
                ng[gx + left][gy + top] = b;
            }
        }
        R.grid = ng;
        R.gridSize = newSize;
        R.heartX += left;
        R.heartY += top;
        R.myX -= left;
        R.myY -= top;
        if (R.isEditing) {
            R.editCurX += left;
            R.editCurY += top;
        }
        x += left;
        y += top;
    }

    Block* b = makeBlock(type, &R, x, y);
    if (type == "spring" && quantity > 1) {
        b->quantity = quantity;
        b->resistance += (quantity - 1) * b->origStrength;
    }
    R.grid[x][y] = b;
    if (b->heart) {
        R.heart = b;
        R.heartX = x;
        R.heartY = y;
    }
    R.totalNumBlocks++;
    recomputeBounds(R);
    calculatePoints(R);
    setupWeapons(R);
    return b;
}

void Game::shrink(Robot& R) {
    recomputeBounds(R);
    int minX = R.minX, maxX = R.maxX, minY = R.minY, maxY = R.maxY;
    // Use the real occupied bounding box (recomputeBounds already does this).
    int gapXY = (maxX - minX) - (maxY - minY);
    int adjX = 0, adjY = 0;
    if (gapXY > 1) adjY = gapXY / 2;
    else if (gapXY < -1) adjX = ((-gapXY) + 1) / 2; // JS: -Math.ceil(gapXY / 2)

    int newWidth = maxX - minX + 1;
    int newHeight = maxY - minY + 1;
    int newSize = std::max(newWidth, newHeight);
    if (newSize <= 0) return;

    std::vector<std::vector<Block*>> ng(newSize, std::vector<Block*>(newSize, nullptr));
    for (int x = minX; x <= maxX; x++) {
        for (int y = minY; y <= maxY; y++) {
            if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) continue;
            Block* b = R.grid[x][y];
            if (!b) continue;
            int nx = x - minX + adjX;
            int ny = y - minY + adjY;
            if (nx < 0 || ny < 0 || nx >= newSize || ny >= newSize) continue;
            ng[nx][ny] = b;
            b->x = nx;
            b->y = ny;
            if (b->heart) {
                R.heart = b;
                R.heartX = nx;
                R.heartY = ny;
            }
        }
    }
    R.grid = ng;
    R.gridSize = newSize;
    int shiftX = R.minX - adjX;
    int shiftY = R.minY - adjY;
    R.myX += shiftX;
    R.myY += shiftY;
    if (R.isEditing) {
        R.editCurX -= shiftX;
        R.editCurY -= shiftY;
    }
    recomputeBounds(R);
}

void Game::rotateBlockPoint(Block* b, int rotation) {
    auto rot = [rotation](int& x, int& y) {
        if (rotation == 1) {
            if (x != 0) { y = x; x = 0; }
            else if (y != 0) { x = -y; y = 0; }
        } else {
            if (x != 0) { y = -x; x = 0; }
            else if (y != 0) { x = y; y = 0; }
        }
    };
    rot(b->pointX, b->pointY);
    rot(b->secondPointX, b->secondPointY);
}

void Game::calculatePoints(Robot& R) {
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b || !b->usePoints) continue;
            if (b->projectile) continue;

            auto springAt = [&](int nx, int ny) -> Block* {
                if (!occupied(R, nx, ny)) return nullptr;
                Block* s = R.grid[nx][ny];
                return (s->type == "spring") ? s : nullptr;
            };
            auto weaponAt = [&](int nx, int ny) -> Block* {
                if (!occupied(R, nx, ny)) return nullptr;
                Block* s = R.grid[nx][ny];
                return (s->isWeapon && s->type != "blinder" && s->type != "scrambler") ? s : nullptr;
            };

            int dir = -1; // 0: left base -> point +x, 1: right base -> point -x,
                          // 2: top base -> point +y, 3: bottom base -> point -y

            if (b->type == "spring") {
                // A spring points at an adjacent weapon if it has one.
                if (weaponAt(x - 1, y)) dir = 3;      // weapon on the left: point left
                else if (weaponAt(x + 1, y)) dir = 1; // weapon on the right: point right
                else if (weaponAt(x, y - 1)) dir = 2; // weapon above: point up
                else if (weaponAt(x, y + 1)) dir = 0; // weapon below: point down
            }
            if (dir == -1 && b->isWeapon) {
                Block* sp = nullptr;
                if (springAt(x - 1, y)) { sp = springAt(x - 1, y); dir = 1; }      // spring on left -> point right
                else if (springAt(x + 1, y)) { sp = springAt(x + 1, y); dir = 0; } // spring on right -> point left
                else if (springAt(x, y - 1)) { sp = springAt(x, y - 1); dir = 3; }
                else if (springAt(x, y + 1)) { sp = springAt(x, y + 1); dir = 2; }
                if (sp) {
                    b->spring = sp;
                    sp->weapon = b;
                }
            }
            if (dir == -1) {
                bool baseL = occupied(R, x - 1, y) && R.grid[x - 1][y]->isBase;
                bool baseR = occupied(R, x + 1, y) && R.grid[x + 1][y]->isBase;
                bool baseU = occupied(R, x, y - 1) && R.grid[x][y - 1]->isBase;
                bool baseD = occupied(R, x, y + 1) && R.grid[x][y + 1]->isBase;
                if (baseL && !baseR) dir = 0;
                else if (baseR && !baseL) dir = 1;
                else if (!baseL && !baseR) {
                    if (baseU && !baseD) dir = 2;
                    else if (baseD && !baseU) dir = 3;
                    else if (baseU && baseD) dir = 3;
                } else { // both horizontal bases: use vertical if unambiguous
                    if (baseU && !baseD) dir = 2;
                    else if (baseD && !baseU) dir = 3;
                    else dir = 3;
                }
            }
            if (dir == 0) { b->pointX = 1; b->pointY = 0; }
            else if (dir == 1) { b->pointX = -1; b->pointY = 0; }
            else if (dir == 2) { b->pointX = 0; b->pointY = 1; }
            else if (dir == 3) { b->pointX = 0; b->pointY = -1; }
        }
    }

    // Register spring/weapon links.
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            if (b->type == "spring") {
                Block* w = nullptr;
                if (occupied(R, x, y + 1) && R.grid[x][y + 1]->isWeapon) w = R.grid[x][y + 1];
                if (occupied(R, x, y - 1) && R.grid[x][y - 1]->isWeapon) w = R.grid[x][y - 1];
                if (occupied(R, x + 1, y) && R.grid[x + 1][y]->isWeapon) w = R.grid[x + 1][y];
                if (occupied(R, x - 1, y) && R.grid[x - 1][y]->isWeapon) w = R.grid[x - 1][y];
                if (w) { b->weapon = w; w->spring = b; }
            }
        }
    }
}

void Game::setupWeapons(Robot& R) {
    R.weapons.clear();
    R.motors.clear();
    R.fans.clear();
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            if (b->isWeapon) R.weapons.push_back(b);
            if (b->type == "motor" || b->type == "spring") R.motors.push_back(b);
            if (b->type == "fan") R.fans.push_back(b);
        }
    }
    for (Block* w : R.weapons) w->weaponStrength = w->origWeaponStrength;
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b || b->type != "spring" || !b->weapon) continue;
            int strength = 1;
            for (int i = 0; i < b->quantity; i++) strength *= 2;
            strength = std::min(MAX_SPEED, strength);
            b->weapon->weaponStrength = std::max(b->weapon->weaponStrength, strength);
        }
    }
    // Fans boost the robot in the direction they point (relative to facing).
    for (int i = 0; i < 4; i++) R.fasterSpeeds[i] = 0;
    for (Block* f : R.fans) {
        int angle = 0;
        if (f->pointX == 1) angle = 180;
        else if (f->pointX == -1) angle = 0;
        else if (f->pointY == -1) angle = 90;
        else if (f->pointY == 1) angle = 270;
        int side = angle / 90 - R.facing;
        if (side < 0) side += 4;
        side %= 4;
        R.fasterSpeeds[side] += 1;
    }
    if (!R.motors.empty()) {
        if (R.selectedMotorInd >= (int)R.motors.size() || R.selectedMotorInd < 0) R.selectedMotorInd = 0;
    } else {
        R.selectedMotorInd = 0;
    }
}

void Game::updateGrid(Robot& R, bool clear) {
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            int ax = R.myX + x, ay = R.myY + y;
            if (!inArena(ax, ay)) continue;
            if (clear) {
                if (gameGrid[ax][ay] == b) gameGrid[ax][ay] = nullptr;
            } else {
                // A ladder that rests on landscape stone stays on top of it.
                if (b->type == "ladder" && gameGrid[ax][ay] != nullptr && gameGrid[ax][ay] != b) continue;
                gameGrid[ax][ay] = b;
            }
        }
    }
}

void Game::updateSpeed(Robot& R) {
    int dir = 0;
    if (R.movY == -1) dir = 1;
    else if (R.movX == 1) dir = 2;
    else if (R.movY == 1) dir = 3;
    dir -= R.facing;
    if (dir < 0) dir += 4;
    dir -= 2;
    if (dir < 0) dir += 4;
    dir %= 4;

    double newFastSpeed = std::pow(2.0, R.fasterSpeeds[dir]);
    if (R.fasterSpeeds[dir] > 0) {
        int mass = (int)std::ceil(R.totalNumBlocks / 8.0) - 1;
        mass = std::max(0, mass);
        double massFactor = std::pow(2.0, mass - 1);
        if (massFactor <= 0) massFactor = 0.5;
        newFastSpeed = std::max(1.0, std::min((double)MAX_SPEED, newFastSpeed / massFactor));
        if (!R.isEnemy) {
            // report boosters like the original does in the message window
            // (only when moving with fans)
        }
    }
    if (R.isEnemy) newFastSpeed = 1.0;
    int nf = std::max(1, (int)std::lround(newFastSpeed));
    if (nf != R.fastSpeed_fixed) R.fastSpeed_fixed = nf;
}

void Game::rotatedDir(int& x, int& y, int rot) {
    if (rot == 1) {
        if (x != 0) { y = x; x = 0; }
        else if (y != 0) { x = -y; y = 0; }
    } else {
        if (x != 0) { y = -x; x = 0; }
        else if (y != 0) { x = y; y = 0; }
    }
}

void Game::rotateRobot(Robot& R, int rotation) {
    if (rotation != 1) rotation = -1;
    int n = R.gridSize;
    std::vector<std::vector<Block*>> ng(n, std::vector<Block*>(n, nullptr));
    for (int x = 0; x < n; x++) {
        for (int y = 0; y < n; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            int nx, ny;
            if (rotation == 1) {
                nx = n - y - 1;
                ny = x;
            } else {
                ny = n - x - 1;
                nx = y;
            }
            ng[nx][ny] = b;
            b->x = nx;
            b->y = ny;
            rotateBlockPoint(b, rotation);
        }
    }
    R.grid = ng;

    R.facing += rotation;
    if (R.facing >= 4) R.facing -= 4;
    if (R.facing < 0) R.facing += 4;

    int newHeartX, newHeartY;
    if (rotation == 1) {
        newHeartX = R.gridSize - R.heartY - 1;
        newHeartY = R.heartX;
    } else {
        newHeartY = R.gridSize - R.heartX - 1;
        newHeartX = R.heartY;
    }
    R.myX -= newHeartX - R.heartX;
    R.myY -= newHeartY - R.heartY;
    R.heartX = newHeartX;
    R.heartY = newHeartY;
    if (R.gridSize > 0 && R.heartX >= 0 && R.heartY >= 0 && R.heartX < n && R.heartY < n) {
        Block* hb = R.grid[R.heartX][R.heartY];
        if (hb && hb->heart) R.heart = hb;
    }
    recomputeBounds(R);
}

bool Game::extractFromOverlap(Robot& R, int maxCount) {
    bool isOverlap = false;
    for (int count = 0; count < maxCount; count++) {
        bool any = false;
        bool left = false, right = false, top = false, bottom = false, center = false;
        for (int x = R.minX; x <= R.maxX; x++) {
            for (int y = R.minY; y <= R.maxY; y++) {
                if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) continue;
                Block* b = R.grid[x][y];
                if (!b) continue;
                int ax = R.myX + x, ay = R.myY + y;
                bool ov = false;
                if (ax < 0) { ov = true; left = true; }
                else if (ax >= numPiecesX) { ov = true; right = true; }
                else if (ay < 0) { ov = true; top = true; }
                else if (ay >= numPiecesY) { ov = true; bottom = true; }
                else {
                    Block* other = gameGrid[ax][ay];
                    if (other != nullptr && other != b) {
                        ov = true;
                        if (x == R.minX) left = true;
                        if (x == R.maxX) right = true;
                        if (y == R.minY) top = true;
                        if (y == R.maxY) bottom = true;
                        if (x > R.minX && x < R.maxX && y > R.minY && y < R.maxY) center = true;
                    }
                }
                if (ov) any = true;
            }
        }
        if (!any) {
            isOverlap = false;
            break;
        }
        isOverlap = true;
        int dx = 0, dy = 0;
        if (left && !right) dx = 1;
        else if (right && !left) dx = -1;
        else if (left && right) dx = (count % 2 == 0) ? 1 : -1;
        if (top && !bottom) dy += 1;
        else if (bottom && !top) dy -= 1;
        else if (top && bottom) dy += (count % 2 == 0) ? 1 : -1;
        if (dx == 0 && dy == 0) {
            if (center || (!left && !right && !top && !bottom)) {
                static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                dx = dirs[count % 4][0];
                dy = dirs[count % 4][1];
            }
        }
        // Prefer not to walk out of the arena (leaving is handled by movement).
        if (dx != 0 || dy != 0) {
            R.myX += dx;
            R.myY += dy;
        }
    }
    return isOverlap;
}

void Game::tryRotate(Robot& R, int rotation) {
    updateGrid(R, true);
    int beforeX = R.myX, beforeY = R.myY;
    int beforeFacing = R.facing;
    rotateRobot(R, rotation);
    bool ok = !extractFromOverlap(R, 8);
    if (!ok) {
        rotateRobot(R, -rotation);
        R.myX = beforeX;
        R.myY = beforeY;
        (void)beforeFacing;
        if (!R.isEnemy) setMessage("Can't rotate - no room!", "red", 8);
    }
    shrink(R);
    recomputeBounds(R);
    updateGrid(R, false);
    setupWeapons(R);

    // Record the turn so a graphical front end can animate it.
    TurnAnim ta;
    ta.owner = &R;
    ta.rotation = rotation > 0 ? 1 : -1;
    ta.ok = ok;
    ta.seq = ++turnSeq;
    turnAnims.push_back(ta);
}

void Game::setMovement(Robot& R, int x, int y) {
    if (x != 0 && (R.myY + R.minY < 0 || R.myY + R.maxY >= numPiecesY)) return;
    if (y != 0 && (R.myX + R.minX < 0 || R.myX + R.maxX >= numPiecesX)) return;
    R.movX = x;
    R.movY = y;
    R.changedDir = true;
}

bool Game::connectedToHeart(Robot& R, int skipX, int skipY) const {
    int total = 0;
    for (int x = 0; x < R.gridSize; x++)
        for (int y = 0; y < R.gridSize; y++) {
            if (x == skipX && y == skipY) continue;
            if (R.grid[x][y]) total++;
        }
    if (total == 0) return true;
    int hx = R.heartX, hy = R.heartY;
    if ((hx == skipX && hy == skipY) || hx < 0 || hy < 0 || hx >= R.gridSize || hy >= R.gridSize ||
        !R.grid[hx][hy])
        return false;
    std::vector<std::vector<char>> seen(R.gridSize, std::vector<char>(R.gridSize, 0));
    std::vector<std::pair<int, int>> stack;
    stack.push_back({hx, hy});
    seen[hx][hy] = 1;
    int count = 0;
    while (!stack.empty()) {
        auto [x, y] = stack.back();
        stack.pop_back();
        count++;
        static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (auto& d : dd) {
            int nx = x + d[0], ny = y + d[1];
            if (nx < 0 || ny < 0 || nx >= R.gridSize || ny >= R.gridSize) continue;
            if (nx == skipX && ny == skipY) continue;
            if (!R.grid[nx][ny] || seen[nx][ny]) continue;
            seen[nx][ny] = 1;
            stack.push_back({nx, ny});
        }
    }
    return count == total;
}

void Game::destroyDisconnected(Robot& R, bool explode) {
    std::vector<Block*> toRemove;
    int hx = R.heartX, hy = R.heartY;
    std::vector<std::vector<char>> seen(R.gridSize, std::vector<char>(R.gridSize, 0));
    if (hx >= 0 && hy >= 0 && hx < R.gridSize && hy < R.gridSize && R.grid[hx][hy]) {
        std::vector<std::pair<int, int>> stack;
        stack.push_back({hx, hy});
        seen[hx][hy] = 1;
        while (!stack.empty()) {
            auto [x, y] = stack.back();
            stack.pop_back();
            static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& d : dd) {
                int nx = x + d[0], ny = y + d[1];
                if (nx < 0 || ny < 0 || nx >= R.gridSize || ny >= R.gridSize) continue;
                if (!R.grid[nx][ny] || seen[nx][ny]) continue;
                seen[nx][ny] = 1;
                stack.push_back({nx, ny});
            }
        }
    }
    for (int x = 0; x < R.gridSize; x++)
        for (int y = 0; y < R.gridSize; y++)
            if (R.grid[x][y] && !seen[x][y]) toRemove.push_back(R.grid[x][y]);
    for (Block* b : toRemove) {
        if (b->destroyed) continue;
        int ax = R.myX + b->x, ay = R.myY + b->y;
        R.grid[b->x][b->y] = nullptr;
        if (inArena(ax, ay) && gameGrid[ax][ay] == b) gameGrid[ax][ay] = nullptr;
        b->destroyed = true;
        R.totalNumBlocks = std::max(0, R.totalNumBlocks - 1);
        if (explode) flyAway(b, ax, ay);
        garbage.push_back(b);
    }
    recomputeBounds(R);
}

void Game::flyAway(const Block* src, int ax, int ay) {
    if (!land || numPiecesX <= 0) return;
    int maxFlyDisX = std::max(6, (int)src->maxFlyDistance * std::max(1, collectableCount) / 3);
    int maxFlyDisY = maxFlyDisX;
    if (src->isSpecial) {
        maxFlyDisX = std::min(maxFlyDisX, numPiecesX / 2);
        maxFlyDisY = std::min(maxFlyDisY, numPiecesY / 2);
    }
    auto roll = [&](int& nx, int& ny) {
        if (fxRng.seededRandomDouble(0, 1) > 0.5) {
            nx = ax + (int)std::floor(fxRng.seededRandomDouble(0, maxFlyDisX)) *
                          ((int)std::lround(fxRng.seededRandomDouble(0, 2)) - 1);
            ny = ay + (int)std::floor(fxRng.seededRandomDouble(5, maxFlyDisY)) *
                          ((int)std::lround(fxRng.seededRandomDouble(0, 2)) - 1);
        } else {
            nx = ax + (int)std::floor(fxRng.seededRandomDouble(5, maxFlyDisX)) *
                          ((int)std::lround(fxRng.seededRandomDouble(0, 2)) - 1);
            ny = ay + (int)std::floor(fxRng.seededRandomDouble(0, maxFlyDisY)) *
                          ((int)std::lround(fxRng.seededRandomDouble(0, 2)) - 1);
        }
    };
    int nx = ax, ny = ay;
    bool inside = false;
    int tries = std::max(1, src->flyAwayRetries);
    for (int r = 0; r <= tries; r++) {
        roll(nx, ny);
        inside = nx > 0 && ny > 0 && nx < numPiecesX - 1 && ny < numPiecesY - 1;
        if (inside && inArena(nx, ny)) {
            bool free =
                gameGrid[nx][ny] == nullptr && inArena(nx + 1, ny) && gameGrid[nx + 1][ny] == nullptr &&
                gameGrid[nx - 1][ny] == nullptr && gameGrid[nx][ny + 1] == nullptr &&
                gameGrid[nx][ny - 1] == nullptr;
            if (!free) inside = false;
        } else {
            inside = false;
        }
        if (inside) break;
    }
    if (!inside) return; // block is lost
    Block* c = makeBlock(src->type, nullptr, nx, ny);
    c->collectable = true;
    gameGrid[nx][ny] = c;
    collectableCount++;
}

void Game::toggleTestMode() {
    if (paused) return;
    testMode = !testMode;
    if (testMode) setMessage("Test mode ON: enemy frozen. T again to exit.", "cyan", 12);
    else setMessage("Test mode OFF.", "green", 6);
}

int Game::addTestCollectables() {
    if (!testMode || paused) return 0;
    if (!land || numPiecesX <= 0 || numPiecesY <= 0) return 0;
    static const char* kTypes[] = {"knife", "spring", "crystal", "blinder", "ladder"};
    const int kCount = (int)(sizeof(kTypes) / sizeof(kTypes[0]));
    int px = player.myX + player.heartX, py = player.myY + player.heartY;
    int added = 0;
    for (int i = 0; i < kCount; i++) {
        std::string type = kTypes[i];
        for (int tries = 0; tries < 80; tries++) {
            int x = px + (int)fxRng.seededRandom(-8, 8);
            int y = py + (int)fxRng.seededRandom(-8, 8);
            if (std::abs(x - px) + std::abs(y - py) < 3) continue;
            if (!inArena(x, y) || gameGrid[x][y] != nullptr) continue;
            Block* c = makeBlock(type, nullptr, x, y);
            c->collectable = true;
            gameGrid[x][y] = c;
            collectableCount++;
            added++;
            break;
        }
    }
    if (added > 0) setMessage("Test collectables added: " + std::to_string(added), "cyan", 8);
    else setMessage("No free floor for test collectables.", "red", 6);
    return added;
}

// Test mode: replace the player's shape with a random enemy-style design that contains the given
// special block. The new shape goes on the nearest free floor so it never overlaps another block.
bool Game::changeTestShape(const std::string& kind) {
    if (!testMode || paused || !land || !player.alive || player.dead) return false;
    EnemyTemplate t;
    bool designOk = true;
    if (kind == "motor") t = designEnemyMotor(fxRng);
    else if (kind == "spring") t = designEnemy(fxRng, true, "");
    else if (kind == "blinder" || kind == "scrambler" || kind == "crystal")
        t = designEnemy(fxRng, false, kind);
    else if (kind == "ladder") {
        // Default 3x3 robot (heart in the middle, knife below) with a random 1 to 4 ladders
        // around its sides, pointing out:
        //   .  L  .  .  .
        //   .  w  w  w  .
        //   L  w  h  w  L
        //   .  w  w  w  .
        //   .  L  k  .  .
        t.cells.assign(5, std::vector<std::string>(5));
        for (int x = 1; x <= 3; x++)
            for (int y = 1; y <= 3; y++) t.cells[x][y] = "wall";
        t.cells[2][2] = "heart";
        t.heartX = 2;
        t.heartY = 2;
        t.cells[2][4] = "knife";
        static const int kSpots[4][2] = {{2, 0}, {0, 2}, {4, 2}, {1, 4}};
        int order[4] = {0, 1, 2, 3};
        for (int i = 3; i > 0; i--) {
            int j = (int)fxRng.seededRandom(0, i);
            if (j < 0) j = 0;
            if (j > i) j = i;
            std::swap(order[i], order[j]);
        }
        int count = (int)fxRng.seededRandom(1, 4);
        count = std::max(1, std::min(4, count));
        for (int i = 0; i < count; i++)
            t.cells[kSpots[order[i]][0]][kSpots[order[i]][1]] = "ladder";
    } else designOk = false;
    int size = designOk ? (int)t.cells.size() : 0;
    if (size <= 0) return false;

    // Old shape: keep its blocks alive for now, but lift them off the arena grid.
    std::vector<std::vector<Block*>> oldGrid = player.grid;
    int oldMyX = player.myX, oldMyY = player.myY;
    int oldHX = player.myX + player.heartX, oldHY = player.myY + player.heartY;
    auto restoreOld = [&]() {
        for (int x = 0; x < player.gridSize; x++) {
            for (int y = 0; y < player.gridSize; y++) {
                Block* b = player.grid[x][y];
                if (!b) continue;
                int gx = oldMyX + x, gy = oldMyY + y;
                if (inArena(gx, gy)) gameGrid[gx][gy] = b;
            }
        }
    };
    updateGrid(player, true);

    int tmplHX = std::max(0, std::min(t.heartX, size - 1));
    int tmplHY = std::max(0, std::min(t.heartY, size - 1));
    auto fits = [&](int ax, int ay) {
        for (int x = 0; x < size; x++) {
            for (int y = 0; y < size; y++) {
                if (t.cells[x][y].empty()) continue;
                int gx = ax + x, gy = ay + y;
                if (!inArena(gx, gy) || gameGrid[gx][gy] != nullptr) return false;
            }
        }
        return true;
    };
    // Nearest free spot to the old heart cell: search rings of growing radius.
    int bestX = 0, bestY = 0;
    bool found = false;
    int maxR = std::max(numPiecesX, numPiecesY) + size;
    for (int r = 0; r <= maxR && !found; r++) {
        for (int dx = -r; dx <= r && !found; dx++) {
            for (int dy = -r; dy <= r && !found; dy++) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                int ax = oldHX - tmplHX + dx, ay = oldHY - tmplHY + dy;
                if (fits(ax, ay)) { bestX = ax; bestY = ay; found = true; }
            }
        }
    }
    if (!found) {
        restoreOld();
        setMessage("No room for a new test shape.", "red", 8);
        return false;
    }

    // Drop the old blocks.
    for (const auto& row : oldGrid)
        for (Block* b : row)
            if (b) { b->destroyed = true; garbage.push_back(b); }

    // Build the new shape.
    player.movX = player.movY = 0;
    player.hasWillMove = false;
    player.willRotate = 0;
    player.isEditing = false;
    player.stairsHere = nullptr;
    player.blindTimer = 0;
    player.scrambleTimer = 0;
    player.gridSize = size;
    player.grid.assign(size, std::vector<Block*>(size, nullptr));
    player.totalNumBlocks = 0;
    player.heart = nullptr;
    player.heartX = tmplHX;
    player.heartY = tmplHY;
    player.myX = bestX;
    player.myY = bestY;
    for (int x = 0; x < size; x++) {
        for (int y = 0; y < size; y++) {
            const std::string& type = t.cells[x][y];
            if (type.empty()) continue;
            Block* b = makeBlock(type, &player, x, y);
            player.grid[x][y] = b;
            if (b->heart) {
                player.heart = b;
                player.heartX = x;
                player.heartY = y;
            }
            player.totalNumBlocks++;
        }
    }
    recomputeBounds(player);
    calculatePoints(player);
    shrink(player);
    setupWeapons(player);
    updateSpeed(player);
    updateGrid(player, false);
    setMessage("Test shape: " + kind, "cyan", 8);
    return true;
}

void Game::collectBlock(Robot& R, Block* c) {
    if (!c || c->destroyed) return;
    int ax = c->x, ay = c->y;
    std::string type = c->type;
    if (inArena(ax, ay) && gameGrid[ax][ay] == c) gameGrid[ax][ay] = nullptr;
    c->destroyed = true;
    garbage.push_back(c);
    collectableCount = std::max(0, collectableCount - 1);
    // As in the browser game, the collected piece joins the robot on the next square along
    // the direction of travel (the robot has already moved one square this tick).
    int gx = ax - R.myX + R.movX, gy = ay - R.myY + R.movY;
    addPiece(R, gx, gy, type);
    if (R.isEnemy) {
        // Enemy simply absorbs the block.
    } else {
        setMessage("Collected a " + type + "!", "gold", 6);
        if (type == "blinder") checkObjectiveEvents("invisible");
        if (type == "spring") checkObjectiveEvents("starfish");
        if (type == "ladder") checkObjectiveEvents("ladder");
    }
    updateSpeed(R);
}

void Game::destroyBlock(Block* b, bool explode) {
    if (!b || b->destroyed) return;
    Robot* owner = b->owner;
    if (b->heart && owner) {
        killRobot(*owner, explode);
        return;
    }
    if (owner == nullptr) {
        if (inArena(b->x, b->y) && gameGrid[b->x][b->y] == b) gameGrid[b->x][b->y] = nullptr;
        if (b->collectable) collectableCount = std::max(0, collectableCount - 1);
        if (b->type == "obstacle") recordChanged(b);
        b->destroyed = true;
        garbage.push_back(b);
        return;
    }
    Robot& R = *owner;
    if (b->projectile) {
        if (inArena(b->x, b->y) && gameGrid[b->x][b->y] == b) gameGrid[b->x][b->y] = nullptr;
        b->destroyed = true;
        garbage.push_back(b);
        return;
    }
    if (b->x >= 0 && b->y >= 0 && b->x < R.gridSize && b->y < R.gridSize && R.grid[b->x][b->y] == b) {
        int ax = R.myX + b->x, ay = R.myY + b->y;
        R.grid[b->x][b->y] = nullptr;
        if (inArena(ax, ay) && gameGrid[ax][ay] == b) gameGrid[ax][ay] = nullptr;
        b->destroyed = true;
        R.totalNumBlocks = std::max(0, R.totalNumBlocks - 1);
        if (explode) flyAway(b, ax, ay);
        garbage.push_back(b);
        recomputeBounds(R);
        destroyDisconnected(R, explode);
        setupWeapons(R);
    } else {
        b->destroyed = true;
        garbage.push_back(b);
    }
}

void Game::killRobot(Robot& R, bool explode) {
    if (R.dead) return;
    R.dead = true;
    R.alive = false;
    R.movX = R.movY = 0;
    R.hasWillMove = false;
    R.willRotate = 0;
    if (R.isEditing) R.isEditing = false;

    struct Item { Block* b; int ax, ay; };
    std::vector<Item> blocks;
    for (int x = 0; x < R.gridSize; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b) continue;
            blocks.push_back({b, R.myX + x, R.myY + y});
            R.grid[x][y] = nullptr;
        }
    }
    for (Item& it : blocks) {
        Block* b = it.b;
        if (b->destroyed) continue;
        b->destroyed = true;
        if (inArena(it.ax, it.ay) && gameGrid[it.ax][it.ay] == b) gameGrid[it.ax][it.ay] = nullptr;
        if (explode) flyAway(b, it.ax, it.ay);
        garbage.push_back(b);
    }
    R.totalNumBlocks = 0;
    R.heart = nullptr;
    R.weapons.clear();
    R.motors.clear();
    R.fans.clear();

    if (R.isEnemy) {
        pendingEnemyKill = true;
        enemyKilledReal = explode;
    } else {
        pendingPlayerRestart = true;
        setMessage("You have lost!", "red", 999);
    }
}

void Game::restartAfterDeath() {
    nearWorld.clear();
    farWorld.clear();
    curSeed = startSeed;
    globalSeed = startGlobalSeed;
    gameGrid.clear();
    numPiecesX = numPiecesY = 0;
    collectableCount = 0;
    enemy = Robot();
    enemyExists = false;
    enemyRespawnIn = 0;
    pendingEnemyKill = false;
    enemyKilledReal = false;
    testMode = false;

    getNearLandscape(startSeed);
    land = &nearWorld[startSeed];
    rebuildGameGrid();
    addPlayer();
    currentObjective = "killEnemy";
    objectiveDone = false;
    objectiveStart = gameTime;
    objectiveDoneTime = 0.0;
    objectiveSchedule = -1;
    objMarkerActive = false;
    setMessage("World " + std::to_string(origSeed) + "  (restarted)", "green", 20);
    if (!noEnemyMode) spawnEnemy();
}

// ---------------------------------------------------------------------------
// Player construction
// ---------------------------------------------------------------------------

void Game::addPlayer() {
    player = Robot();
    player.kind = "player";
    player.isEnemy = false;
    player.alive = true;
    player.dead = false;
    player.born = true;
    player.readyToMove = true;
    player.facing = 2;
    player.origFacing = 2;
    player.gridSize = 8;
    player.grid.assign(8, std::vector<Block*>(8, nullptr));
    player.myX = land ? land->playerX : 0;
    player.myY = land ? land->playerY : 0;

    // Standard robot from addStandardPlayerPieces(): heart at (1,2) in the
    // original 3-wide layout; we build around a heart at (3,3).
    int hx = 3, hy = 3;
    addPiece(player, hx, hy, "heart");
    struct Piece { const char* type; int dx, dy; };
    static const Piece layout[] = {
        {"wall", -1, -1}, {"wall", 0, -1}, {"wall", 1, -1},
        {"wall", -1, 0},                   {"wall", 1, 0},
        {"wall", -1, 1},  {"wall", 0, 1},  {"wall", 1, 1},
        {"knife", 0, 2},
    };
    for (const Piece& p : layout) addPiece(player, hx + p.dx, hy + p.dy, p.type);
    shrink(player);
    player.myX = land ? land->playerX : player.myX;
    player.myY = land ? land->playerY : player.myY;
    extractFromOverlap(player, 40);
    player.minX = player.minX; // bounds already computed
    // The original gives the player 3 of each test block at the start.
    for (int i = 0; i < 3; i++) {
        for (const char* t : {"wall", "knife", "motor", "spring", "ladder", "fan"})
            addToInventory(player, t);
    }
    player.selectedType = -1;
    player.isEditing = false;
    player.movX = player.movY = 0;
    player.hasWillMove = false;
    player.willRotate = 0;
    player.fastSpeed_fixed = 1;
    player.blindTimer = 0;
    player.scrambleTimer = 0;
    setupWeapons(player);
    recomputeBounds(player);
    updateGrid(player, false);
}

// ---------------------------------------------------------------------------
// Inventory / edit mode
// ---------------------------------------------------------------------------

void Game::addToInventory(Robot& R, const std::string& type) {
    for (size_t i = 0; i < R.invTypes.size(); i++) {
        if (R.invTypes[i] == type) {
            R.invQuants[i]++;
            return;
        }
    }
    R.invTypes.push_back(type);
    R.invQuants.push_back(1);
}

void Game::removeInventoryAt(Robot& R, int index) {
    if (index < 0 || index >= (int)R.invTypes.size()) return;
    R.invTypes.erase(R.invTypes.begin() + index);
    R.invQuants.erase(R.invQuants.begin() + index);
    if (R.selectedType == index) {
        R.selectedType = R.invTypes.empty() ? -1 : std::min(index, (int)R.invTypes.size() - 1);
    } else if (R.selectedType > index) {
        R.selectedType--;
    }
}

void Game::enterEdit(Robot& R) {
    if (R.isEditing) return;
    R.isEditing = true;
    R.movX = R.movY = 0;
    R.hasWillMove = false;
    R.willRotate = 0;
    R.editCurX = R.heartX;
    R.editCurY = R.heartY;
    if (R.selectedType >= (int)R.invTypes.size()) R.selectedType = -1;
    if (R.selectedType < 0 && !R.invTypes.empty()) R.selectedType = 0; // default addee
    setMessage("EDIT MODE: click add/remove, right click next block, heart or Space done", "yellow", 40);
}

void Game::leaveEdit(Robot& R) {
    if (!R.isEditing) return;
    R.isEditing = false;
    shrink(R);
    recomputeBounds(R);
    updateGrid(R, true);
    updateGrid(R, false);
    setupWeapons(R);
    updateSpeed(R);
    R.changedDir = true;
    setMessage("Back to moving!", "green", 6);
}

void Game::moveEditCursor(Robot& R, int dx, int dy) {
    int nx = R.editCurX + dx, ny = R.editCurY + dy;
    nx = std::max(-1, std::min(nx, R.gridSize));
    ny = std::max(-1, std::min(ny, R.gridSize));
    R.editCurX = nx;
    R.editCurY = ny;
}

bool Game::isAddable(const Robot& R, int gx, int gy) const {
    if (gx < -1 || gy < -1 || gx > R.gridSize || gy > R.gridSize) return false;
    if (gx >= 0 && gy >= 0 && gx < R.gridSize && gy < R.gridSize && R.grid[gx][gy]) return false;
    int ax = R.myX + gx, ay = R.myY + gy;
    if (!inArena(ax, ay)) return false;
    if (gameGrid[ax][ay] != nullptr) return false;
    // must touch an existing block of this robot
    static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (auto& d : dd) {
        int nx = gx + d[0], ny = gy + d[1];
        if (nx < 0 || ny < 0 || nx >= R.gridSize || ny >= R.gridSize) continue;
        if (R.grid[nx][ny]) return true;
    }
    return false;
}

bool Game::placeEditBlock(Robot& R, int gx, int gy) {
    if (R.selectedType < 0 || R.selectedType >= (int)R.invTypes.size()) {
        setMessage("Select a block from the inventory first (1-9).", "red", 8);
        return false;
    }
    if (!isAddable(R, gx, gy)) {
        setMessage("Can't add a block there.", "red", 8);
        return false;
    }
    std::string type = R.invTypes[R.selectedType];
    addPiece(R, gx, gy, type);
    R.invQuants[R.selectedType]--;
    if (R.invQuants[R.selectedType] <= 0) removeInventoryAt(R, R.selectedType);
    updateGrid(R, false);
    setupWeapons(R);
    updateSpeed(R);
    R.changedDir = true;
    setMessage("Added a " + type + ".", "green", 6);
    if (type == "ladder") checkObjectiveEvents("ladder");
    return true;
}

void Game::editPreviewPoint(const Robot& R, int gx, int gy, const std::string& type, int& outX, int& outY) const {
    outX = 0;
    outY = 0;
    Block* nb = makeBlock(type, const_cast<Robot*>(&R), gx, gy);
    bool usePoints = nb->usePoints, isWeapon = nb->isWeapon;
    delete nb;
    if (!usePoints) return;
    auto cellAt = [&](int x, int y) -> const Block* {
        if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) return nullptr;
        return R.grid[x][y];
    };
    auto springAt = [&](int x, int y) {
        const Block* c = cellAt(x, y);
        return c && c->type == "spring";
    };
    auto weaponAt = [&](int x, int y) {
        const Block* c = cellAt(x, y);
        return c && c->isWeapon && c->type != "blinder" && c->type != "scrambler";
    };
    int dir = -1; // same mapping as calculatePoints
    if (type == "spring") {
        if (weaponAt(gx - 1, gy)) dir = 3;
        else if (weaponAt(gx + 1, gy)) dir = 1;
        else if (weaponAt(gx, gy - 1)) dir = 2;
        else if (weaponAt(gx, gy + 1)) dir = 0;
    }
    if (dir == -1 && isWeapon) {
        if (springAt(gx - 1, gy)) dir = 1;
        else if (springAt(gx + 1, gy)) dir = 0;
        else if (springAt(gx, gy - 1)) dir = 3;
        else if (springAt(gx, gy + 1)) dir = 2;
    }
    if (dir == -1) {
        auto baseAt = [&](int x, int y) {
            const Block* c = cellAt(x, y);
            return c && c->isBase;
        };
        bool baseL = baseAt(gx - 1, gy), baseR = baseAt(gx + 1, gy);
        bool baseU = baseAt(gx, gy - 1), baseD = baseAt(gx, gy + 1);
        if (baseL && !baseR) dir = 0;
        else if (baseR && !baseL) dir = 1;
        else if (!baseL && !baseR) {
            if (baseU && !baseD) dir = 2;
            else if (baseD && !baseU) dir = 3;
            else if (baseU && baseD) dir = 3;
        } else {
            if (baseU && !baseD) dir = 2;
            else if (baseD && !baseU) dir = 3;
            else dir = 3;
        }
    }
    if (dir == 0) { outX = 1; outY = 0; }
    else if (dir == 1) { outX = -1; outY = 0; }
    else if (dir == 2) { outX = 0; outY = 1; }
    else if (dir == 3) { outX = 0; outY = -1; }
}

bool Game::deleteEditBlock(Robot& R, int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= R.gridSize || gy >= R.gridSize || !R.grid[gx][gy]) {
        setMessage("No block there.", "red", 6);
        return false;
    }
    Block* b = R.grid[gx][gy];
    if (b->heart) {
        setMessage("Can't modify the heart!", "red", 8);
        return false;
    }
    if (!connectedToHeart(R, gx, gy)) {
        setMessage("Can't remove that - it holds the robot together!", "red", 8);
        return false;
    }
    std::string type = b->type;
    int ax = R.myX + gx, ay = R.myY + gy;
    R.grid[gx][gy] = nullptr;
    if (inArena(ax, ay) && gameGrid[ax][ay] == b) gameGrid[ax][ay] = nullptr;
    R.totalNumBlocks = std::max(0, R.totalNumBlocks - 1);
    b->destroyed = true;
    garbage.push_back(b);
    recomputeBounds(R);
    addToInventory(R, type);
    setupWeapons(R);
    updateSpeed(R);
    R.changedDir = true;
    setMessage("Removed a " + type + " (back in inventory).", "green", 6);
    return true;
}

// ---------------------------------------------------------------------------
// Objectives
// ---------------------------------------------------------------------------

void Game::completeObjective() {
    if (objectiveDone) return;
    objectiveDone = true;
    objectiveDoneTime = gameTime - objectiveStart;
    if (currentObjective == "killEnemy") {
        objectiveSchedule = 6;
        objMarkerActive = false;
    } else {
        objMarkerActive = false;
        objectiveSchedule = 10;
    }
}

void Game::nextObjectiveForArena() {
    if (!land) return;
    currentObjective = land->obj;
    objectiveDone = false;
    objectiveStart = gameTime;
    objMarkerActive = true;
    objectiveSchedule = -1;
}

void Game::checkObjectiveEvents(const std::string& event) {
    if (objectiveDone || event.empty()) return;
    if (currentObjective == event) {
        completeObjective();
        setMessage("Objective complete: " + objectiveText(currentObjective), "gold", 14);
    }
}

// ---------------------------------------------------------------------------
// Main tick
// ---------------------------------------------------------------------------

int Game::playerStepsPerTick() const {
    int s = player.fastSpeed_fixed;
    if (s < 1) s = 1;
    return std::min(s, MAX_SPEED);
}

// Mirror the robot across the axis given by the direction (x or y). Used when climbing.
void Game::flipRobot(Robot& R, int dirX, int dirY) {
    int n = R.gridSize;
    std::vector<std::vector<Block*>> ng(n, std::vector<Block*>(n, nullptr));
    for (int x = 0; x < n; x++) {
        for (int y = 0; y < n; y++) {
            Block* b = R.grid[x][y];
            int nx = dirX != 0 ? n - 1 - x : x;
            int ny = dirY != 0 ? n - 1 - y : y;
            ng[nx][ny] = b;
            if (!b) continue;
            b->x = nx;
            b->y = ny;
            if (dirX != 0) {
                b->pointX = -b->pointX;
                b->secondPointX = -b->secondPointX;
            } else {
                b->pointY = -b->pointY;
                b->secondPointY = -b->secondPointY;
            }
        }
    }
    R.grid = ng;
    if (dirX != 0) R.heartX = n - 1 - R.heartX;
    if (dirY != 0) R.heartY = n - 1 - R.heartY;
    R.facing = (R.facing + 2) % 4;
    recomputeBounds(R);
}

// Climb over a wall with a ladder (port of ladder.js flipOwner / confirmClimb).
// The robot moves in the ladder's pointing direction when the ladder is pressed
// against landscape stone (or rests on it after a climb). It ends up on the other
// side of the wall, mirrored, with the ladder still on the wall cell. If the wall
// reaches the edge of the arena, the player climbs into the next world. If there
// is no room, the robot stays put and the front end plays the flip part way and back.
bool Game::tryClimb(Robot& R) {
    if (R.movX == 0 && R.movY == 0) return false;
    int lx = -1, ly = -1;
    for (int x = 0; x < R.gridSize && lx < 0; x++) {
        for (int y = 0; y < R.gridSize; y++) {
            Block* b = R.grid[x][y];
            if (!b || b->type != "ladder") continue;
            if (b->pointX == R.movX && b->pointY == R.movY) {
                lx = x;
                ly = y;
                break;
            }
        }
    }
    if (lx < 0) return false;

    const int px = R.movX, py = R.movY;
    const int ladAbsX = R.myX + lx, ladAbsY = R.myY + ly;
    const float oldHeartCX = R.myX + R.heartX + 0.5f;
    const float oldHeartCY = R.myY + R.heartY + 0.5f;

    auto isStone = [&](int x, int y) {
        if (!inArena(x, y)) return false;
        Block* b = gameGrid[x][y];
        return b != nullptr && b->owner == nullptr && !b->collectable;
    };
    auto recordClimb = [&](bool blocked) {
        ClimbAnim ca;
        ca.owner = &R;
        ca.dirX = px;
        ca.dirY = py;
        ca.blocked = blocked;
        if (blocked) ca.partial = (float)fxRng.seededRandomDouble(0.8, 0.99);
        ca.fromHeartX = oldHeartCX;
        ca.fromHeartY = oldHeartCY;
        ca.seq = ++climbSeq;
        climbAnims.push_back(ca);
    };
    // A blocked climb flips part way and back. Stop the robot so it flips once and waits
    // for the next move key (as in the browser game, where the ladder loses its target).
    auto blockedClimb = [&]() {
        recordClimb(true);
        R.movX = R.movY = 0;
        R.hasWillMove = false;
        if (!R.isEnemy) setMessage("No room to climb!", "red", 8);
    };
    // Find the first stone cell along the travel direction (the ladder's own cell
    // can be stone after a climb, or the cell just in front of the ladder).
    int wx = ladAbsX, wy = ladAbsY;
    bool onStone = isStone(wx, wy);
    if (!onStone) {
        wx += px;
        wy += py;
        if (!isStone(wx, wy)) return false;
        // The move onto the wall must not be stopped by another block. A knife that is still
        // cutting through a landscape block stops the robot the same way a wall block does, so
        // let the normal move handle the collision and let the knife keep damaging the block.
        // The ladder climbs once that block is gone and the ladder rests on the wall.
        for (int x = R.minX; x <= R.maxX; x++) {
            for (int y = R.minY; y <= R.maxY; y++) {
                if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) continue;
                Block* b = R.grid[x][y];
                if (!b || b->type == "ladder") continue;
                int ax = R.myX + x + px, ay = R.myY + y + py;
                if (!inArena(ax, ay)) continue;
                Block* other = gameGrid[ax][ay];
                if (other && other != b && other->owner != &R && !other->collectable) return false;
            }
        }
    }
    // Skip the wall strip and find the first cell beyond it.
    int guard = 0;
    while (isStone(wx, wy) && guard++ < 64) {
        wx += px;
        wy += py;
    }
    if (!inArena(wx, wy)) {
        // The stone strip reaches the edge of the arena: climb into the next world.
        if (!R.isEnemy && inArena(R.myX + R.heartX, R.myY + R.heartY)) {
            leaveArena(px, py, true, lx, ly);
            return true;
        }
        blockedClimb();
        return true;
    }
    if (gameGrid[wx][wy] == nullptr) {
        // wx,wy = first free cell; the ladder lands on the last wall cell before it.
        int lastX = wx - px, lastY = wy - py;
        int n = R.gridSize;
        int nlx = (px != 0) ? (n - 1 - lx) : lx;
        int nly = (py != 0) ? (n - 1 - ly) : ly;
        int newMyX = (px != 0) ? (lastX - nlx) : (ladAbsX - nlx);
        int newMyY = (py != 0) ? (lastY - nly) : (ladAbsY - nly);

        int oldMyX = R.myX, oldMyY = R.myY;
        updateGrid(R, true);
        flipRobot(R, px, py);
        R.myX = newMyX;
        R.myY = newMyY;
        bool ok = true;
        for (int x = R.minX; x <= R.maxX && ok; x++) {
            for (int y = R.minY; y <= R.maxY && ok; y++) {
                Block* b = R.grid[x][y];
                if (!b || b->type == "ladder") continue;
                int ax = R.myX + x, ay = R.myY + y;
                if (!inArena(ax, ay) || gameGrid[ax][ay] != nullptr) ok = false;
            }
        }
        if (ok) {
            updateGrid(R, false);
            recomputeBounds(R);
            setupWeapons(R);
            updateSpeed(R);
            recordClimb(false);
            if (!R.isEnemy) setMessage("You climbed over the wall!", "green", 6);
            return true;
        }
        // No room on the other side: flip back and stay put.
        flipRobot(R, px, py);
        R.myX = oldMyX;
        R.myY = oldMyY;
        updateGrid(R, false);
        blockedClimb();
        return true;
    }
    // No floor beyond the wall (blocked by a robot or collectable): flip back.
    blockedClimb();
    return true;
}

void Game::robotStep(Robot& R) {
    if (!R.alive || R.dead) return;
    R.alreadyMagiced = false;
    if (R.isEditing) return;
    R.stairsHere = nullptr;

    if (R.willRotate != 0) {
        int rot = R.willRotate;
        R.willRotate = 0;
        tryRotate(R, rot);
        return;
    }
    if (R.hasWillMove) {
        int nx = R.willMoveX, ny = R.willMoveY;
        R.hasWillMove = false;
        setMovement(R, nx, ny);
    }
    if (R.movX == 0 && R.movY == 0) return;
    updateSpeed(R);

    // Ladder: climb over a wall in front of the ladder.
    if (tryClimb(R)) return;

    updateGrid(R, true);
    int beforeX = R.myX, beforeY = R.myY;
    R.myX += R.movX;
    R.myY += R.movY;
    R.jumpedBack = false;
    R.blocked = false;
    R.blockedByLandscape = false;
    bool collided = checkCollision(R);
    if (collided) {
        R.myX = beforeX;
        R.myY = beforeY;
        updateGrid(R, false);
        if (!R.isEnemy && R.blockedByLandscape) {
            setMessage("Route blocked by stone! Back up or turn.", "red", 8);
        }
        return;
    }
    if (R.dead) return;
    updateGrid(R, false);

    if (!R.isEnemy) {
        if (R.myX + R.minX >= numPiecesX) leaveArena(1, 0);
        else if (R.myX + R.maxX < 0) leaveArena(-1, 0);
        else if (R.myY + R.minY >= numPiecesY) leaveArena(0, 1);
        else if (R.myY + R.maxY < 0) leaveArena(0, -1);
    } else {
        if (R.myX + R.minX >= numPiecesX || R.myX + R.maxX < 0 || R.myY + R.minY >= numPiecesY ||
            R.myY + R.maxY < 0) {
            killRobot(R, false);
        }
    }
}

void Game::tick() {
    if (paused) return;
    armSlides.clear();
    turnAnims.clear();
    climbAnims.clear();
    ticks++;
    if (messageTimer > 0) {
        messageTimer--;
        if (messageTimer == 0) {
            message = defaultMessage();
            messageColor = "green";
        }
    }
    if (player.blindTimer > 0) player.blindTimer--;
    if (player.scrambleTimer > 0) player.scrambleTimer--;
    if (enemyExists && !testMode) {
        if (enemy.blindTimer > 0) enemy.blindTimer--;
        if (enemy.scrambleTimer > 0) enemy.scrambleTimer--;
        if (enemy.aiMotorCooldown > 0 && !enemy.isThief) enemy.aiMotorCooldown--;
    }
    if (objectiveSchedule > 0) {
        objectiveSchedule--;
        if (objectiveSchedule == 0) {
            objectiveSchedule = -1;
            if (land) {
                currentObjective = land->obj;
                objectiveDone = false;
                objectiveStart = gameTime;
                objMarkerActive = true;
            }
        }
    }

    if (player.alive && !player.dead && !pendingPlayerRestart) {
        // Apply the player's pending input first. The browser game changes direction first,
        // recalculates the fan speed for the new direction and facing, then moves.
        bool inputChanged = false;
        if (player.willRotate != 0) {
            int rot = player.willRotate;
            player.willRotate = 0;
            // A turn may be more than one quarter turn (a diagonal mouse click). All the
            // quarter turns happen in this tick and play as one fast turn animation.
            int sign = rot > 0 ? 1 : -1;
            int count = std::min(3, std::abs(rot));
            size_t animStart = turnAnims.size();
            bool allOk = true;
            int done = 0;
            for (int i = 0; i < count; i++) {
                tryRotate(player, sign);
                done++;
                bool stepOk = turnAnims.size() > animStart && turnAnims.back().ok;
                if (!stepOk) {
                    allOk = false;
                    break;
                }
            }
            if (done > 1 && turnAnims.size() > animStart) {
                long long lastSeq = turnAnims.back().seq;
                turnAnims.resize(animStart);
                TurnAnim ta;
                ta.owner = &player;
                ta.rotation = sign * done;
                ta.ok = allOk;
                ta.seq = lastSeq;
                turnAnims.push_back(ta);
            }
            inputChanged = true;
        }
        if (player.hasWillMove) {
            int nx = player.willMoveX, ny = player.willMoveY;
            player.hasWillMove = false;
            setMovement(player, nx, ny);
            inputChanged = true;
        }
        if (inputChanged || player.movX != 0 || player.movY != 0) updateSpeed(player);
        int steps = playerStepsPerTick();
        for (int i = 0; i < steps; i++) {
            if (pendingPlayerRestart || pendingEnemyKill || !player.alive || player.dead) break;
            robotStep(player);
        }
    }

    // Test mode freezes the enemy: no AI, no movement, no respawn countdown.
    if (!testMode && enemyExists && enemy.alive && !enemy.dead && !pendingPlayerRestart && !pendingEnemyKill) {
        if (enemy.isThief) thiefThink(enemy);
        else enemyThink(enemy);
        if (enemyExists && enemy.alive && !enemy.dead) robotStep(enemy);
    }

    gameTime += tickSeconds;

    if (pendingEnemyKill) {
        bool wasThief = enemy.isThief;
        bool real = enemyKilledReal;
        pendingEnemyKill = false;
        enemyKilledReal = false;
        enemyExists = false;
        enemy = Robot();
        auto nextInterval = [&]() {
            int iv = (fxRng.seededRandomDouble(0, 1) < 0.9) ? 1 : (int)fxRng.seededRandom(10, 20);
            return std::max(1, iv);
        };
        if (wasThief) {
            // The thief either escaped or was destroyed; the normal enemy comes back.
            if (real) setMessage("Thiefbot destroyed!", "gold", 10);
            else setMessage("The thief got away!", "yellow", 12);
            if (!noEnemyMode) enemyRespawnIn = nextInterval();
        } else if (real) {
            if (currentObjective == "killEnemy" && !objectiveDone) {
                completeObjective();
                setMessage("Enemybot destroyed! Objective complete.", "gold", 16);
            } else {
                setMessage("Enemybot destroyed!", "gold", 10);
            }
            // Thief chance (as in enemy.js die()): based on the special blocks waiting on the grid.
            int specialCols = 0;
            for (int x = 0; x < numPiecesX; x++)
                for (int y = 0; y < numPiecesY; y++) {
                    Block* b = gameGrid[x][y];
                    if (b && b->collectable && (b->isSpecial || b->isWeapon)) specialCols++;
                }
            double p = std::max(0.01, std::min(0.9, specialCols * 0.4));
            pendingThief = collectableCount > 0 && fxRng.seededRandomDouble(0, 1) < p;
            if (!noEnemyMode) enemyRespawnIn = nextInterval();
        } else {
            // The enemy left the arena (not a real kill): bring a new one back later.
            enemyRespawnIn = noEnemyMode ? 0 : (pendingThief ? 1 : 1);
        }
    }
    if (enemyRespawnIn > 0 && !enemyExists && !testMode) {
        enemyRespawnIn--;
        if (enemyRespawnIn == 0 && !noEnemyMode) {
            if (pendingThief) {
                pendingThief = false;
                spawnThief();
            } else {
                spawnEnemy();
            }
        }
    }
    if (pendingPlayerRestart) {
        pendingPlayerRestart = false;
        restartAfterDeath();
    }

    // Take the stairs one tick after the key press, as the browser game does.
    if (willGoDownStairs) {
        if (player.alive && !player.dead && player.stairsHere) descendStairs();
        else willGoDownStairs = false;
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void Game::inputMove(int dx, int dy) {
    if (paused || !player.alive || player.dead) return;
    if (player.isEditing) {
        moveEditCursor(player, dx, dy);
        return;
    }
    if (player.scrambleTimer > 0) {
        // scrambled controls: rotate the requested direction
        int rx = dx, ry = dy;
        int off = ((scrambleOffset % 4) + 4) % 4;
        for (int i = 0; i < off; i++) rotatedDir(rx, ry, 1);
        dx = rx;
        dy = ry;
    }
    player.hasWillMove = true;
    player.willMoveX = dx;
    player.willMoveY = dy;
}

void Game::inputRotate(int rot) {
    if (paused || !player.alive || player.dead || player.isEditing) return;
    if (rot > 3) rot = 3;
    if (rot < -3) rot = -3;
    player.willRotate = rot;
}

void Game::inputEditToggle() {
    if (paused || !player.alive || player.dead) return;
    if (player.isEditing) leaveEdit(player);
    else {
        player.movX = player.movY = 0;
        player.hasWillMove = false;
        enterEdit(player);
    }
}

void Game::inputConfirm() {
    if (paused || !player.alive || player.dead) return;
    if (player.isEditing) {
        placeEditBlock(player, player.editCurX, player.editCurY);
        return;
    }
    if (player.stairsHere) willGoDownStairs = true;
}

void Game::inputDelete() {
    if (paused || !player.alive || player.dead) return;
    if (player.isEditing) deleteEditBlock(player, player.editCurX, player.editCurY);
}

void Game::inputSelectInventory(int index) {
    if (!player.isEditing) return;
    if (index < 0 || index >= (int)player.invTypes.size()) return;
    player.selectedType = index;
    setMessage("Selected " + player.invTypes[index] + ".", "green", 4);
}

void Game::inputNextMotor() {
    if (paused || !player.alive || player.dead) return;
    if (player.motors.empty()) {
        setMessage("You have no motor or spring.", "red", 6);
        return;
    }
    player.selectedMotorInd = (player.selectedMotorInd + 1) % (int)player.motors.size();
    Block* m = player.motors[player.selectedMotorInd];
    setMessage("Selected " + m->type + " #" + std::to_string(player.selectedMotorInd + 1) + ".", "cyan", 6);
}

void Game::inputFire() {
    if (paused || !player.alive || player.dead || player.isEditing) return;
    fireSelected(player);
}

void Game::togglePause() { paused = !paused; }

} // namespace fr
