// Port of enemyFactory.js: designEnemy (plain / knife-only robot template),
// plus the arena generator from landscape.js.
#include "landscape.hpp"
#include <algorithm>
#include <cmath>

namespace fr {

static const int NUM_SPEEDS = 4; // log2(16)

struct TempBlock {
    std::string type;
    int x = 0, y = 0;
};

EnemyTemplate designEnemy(Rng& rng, bool addSprings, const std::string& special) {
    int size = (int)rng.seededRandom(6, 9);
    int numBlocks = (int)rng.seededRandom(5, (size - 2) * (size - 2));
    std::string wallType = "wall";

    if (special == "crystal") {
        size = (int)rng.seededRandom(4, 7);
        numBlocks = (int)rng.seededRandom(5, (size - 2) * (size - 2));
        wallType = "crystal";
    }

    std::vector<std::vector<std::string>> g(size, std::vector<std::string>(size));
    std::vector<TempBlock> blockArray;
    std::vector<std::pair<int, int>> options; // (side, block index)

    for (int i = 0; i < numBlocks; i++) {
        int newX = -1, newY = -1;
        bool dontAdd = false;
        if (i == 0) {
            newX = (int)rng.seededRandom(1, size - 2);
            newY = (int)rng.seededRandom(1, size - 2);
        } else {
            bool wrongPlace = true;
            int guard = 0;
            while (wrongPlace && guard++ < 500) {
                int index = 0;
                if (options.size() > 1) index = (int)rng.seededRandom(0, (double)options.size() - 1);
                else if (options.empty()) {
                    dontAdd = true;
                    newX = (int)rng.seededRandom(1, size - 1);
                    newY = (int)rng.seededRandom(1, size - 1);
                    int g2 = 0;
                    while (g2++ < 200 && newX >= 1 && newX < size && newY >= 1 && newY < size &&
                           g[newX][newY].empty()) {
                        newX = (int)rng.seededRandom(1, size - 1);
                        newY = (int)rng.seededRandom(1, size - 1);
                    }
                    wrongPlace = false;
                }
                if (!dontAdd) {
                    if (index < 0 || index >= (int)options.size()) break;
                    auto option = options[index];
                    if (option.second < 0 || option.second >= (int)blockArray.size()) break;
                    TempBlock& oldBlock = blockArray[option.second];
                    newX = oldBlock.x;
                    newY = oldBlock.y;
                    if (option.first == 0) newX -= 1;
                    else if (option.first == 1) newX += 1;
                    else if (option.first == 2) newY -= 1;
                    else if (option.first == 3) newY += 1;

                    if (newX < 1 || newX >= size - 1 || newY < 1 || newY >= size - 1 ||
                        !g[newX][newY].empty()) {
                        options.erase(options.begin() + index);
                        wrongPlace = true;
                    } else {
                        wrongPlace = false;
                    }
                }
            }
        }

        if (!dontAdd && newX >= 0 && newX < size && newY >= 0 && newY < size && g[newX][newY].empty()) {
            g[newX][newY] = wallType;
            blockArray.push_back({wallType, newX, newY});
            int idx = (int)blockArray.size() - 1;
            if (newX > 1) options.push_back({0, idx});
            if (newX < size - 2) options.push_back({1, idx});
            if (newY > 1) options.push_back({2, idx});
            if (newY < size - 2) options.push_back({3, idx});
        }
    }

    // Knives (and the special block, if any) around the perimeter.
    int numKnives = 1;
    if ((rng.seededRandom(0, 1) == 0 && !special.empty()) || !special.empty())
        numKnives = (int)rng.seededRandom(2, 4);
    if (addSprings) numKnives += 3;

    int nKnives = 0;
    for (int pd = 1; pd < size / 2 && nKnives < numKnives; pd++) {
        std::vector<std::pair<int, int>> opts;
        for (int al = pd; al < size - pd; al++)
            for (int ws = 0; ws < 4; ws++) opts.push_back({al, ws});

        while (!opts.empty() && nKnives < numKnives) {
            int ind = 0;
            if (opts.size() > 1) ind = (int)rng.seededRandom(0, (double)opts.size() - 1);
            int option = opts[ind].first;
            int side = opts[ind].second;
            opts.erase(opts.begin() + ind);

            int x = 0, y = 0, nextoX = 0, nextoY = 0;
            if (side == 1) { // top, work downwards
                x = option; y = pd; nextoX = x; nextoY = y - 1;
            } else if (side == 2) { // right, work leftwards
                x = size - pd - 1; y = option; nextoX = x + 1; nextoY = y;
            } else if (side == 3) { // bottom
                y = size - pd - 1; x = option; nextoX = x; nextoY = y + 1;
            } else { // left
                x = pd; y = option; nextoX = x - 1; nextoY = y;
            }
            if (x < 0 || x >= size || y < 0 || y >= size || nextoX < 0 || nextoX >= size ||
                nextoY < 0 || nextoY >= size)
                continue;

            if (!g[x][y].empty() && g[x][y] == wallType) {
                if (g[nextoX][nextoY].empty()) {
                    std::string type = "knife";
                    if (!special.empty() &&
                        (nKnives == 0 ||
                         (nKnives < numKnives - 1 && rng.seededRandomDouble(0, 1) < 0.5)))
                        type = special;
                    g[nextoX][nextoY] = type;
                    if (addSprings && rng.seededRandomDouble(0, 1) < 0.6) {
                        int strength = (int)rng.seededRandom(2, NUM_SPEEDS);
                        g[x][y] = "spring";
                        (void)strength; // spring quantity is stored when the robot is built
                    }
                    nKnives += 1;
                }
            }
        }
    }

    // Heart: weighted towards the centre.
    EnemyTemplate out;
    out.cells = g;
    bool heartAdded = false;
    int guard = 0;
    while (!blockArray.empty() && !heartAdded && guard++ < 500) {
        int index = (int)rng.seededRandom(0, (double)blockArray.size() - 1);
        if (index < 0 || index >= (int)blockArray.size()) index = 0;
        int x = blockArray[index].x;
        int y = blockArray[index].y;
        if (blockArray[index].type == wallType) {
            double cx = std::min((double)(size - x), (double)x) / (size / 2.0);
            double cy = std::min((double)(size - y), (double)y) / (size / 2.0);
            double centrality = std::pow(std::min(cx, cy), 4.0);
            if (rng.seededRandomDouble(0, 1) < centrality) {
                g[x][y] = "heart";
                blockArray.erase(blockArray.begin() + index);
                heartAdded = true;
                out.heartX = x;
                out.heartY = y;
            } else {
                blockArray.erase(blockArray.begin() + index);
            }
        } else {
            blockArray.erase(blockArray.begin() + index);
        }
    }
    if (!heartAdded) {
        // Fallback: put the heart on the first wall block.
        out.heartX = size / 2;
        out.heartY = size / 2;
        for (int x = 0; x < size && !heartAdded; x++)
            for (int y = 0; y < size && !heartAdded; y++)
                if (g[x][y] == wallType) {
                    g[x][y] = "heart";
                    out.heartX = x;
                    out.heartY = y;
                    heartAdded = true;
                }
        if (!heartAdded) { // no blocks at all: 1x1 heart
            g.assign(1, std::vector<std::string>(1, "heart"));
            out.heartX = out.heartY = 0;
        }
    }
    out.cells = g; // copy after the heart (and fallbacks) has been placed
    return out;
}


// ---------------------------------------------------------------------------
// Motor enemy factory (port of enemyFactory.js: designEnemyMotor / designMotor)
// ---------------------------------------------------------------------------
static const int MAX_MOT_WIDTH = 5;

static void designMotorPart(Rng& rng, std::vector<std::vector<std::string>>& grid, int moveX, int moveY,
                            int motorX, int motorY, int minLength, int maxLength, int thickness,
                            std::vector<std::pair<int, int>>& outermostBlocks) {
    const int size = (int)grid.size();
    auto inGrid = [&](int x, int y) { return x >= 0 && y >= 0 && x < size && y < size; };
    auto clearCell = [&](int x, int y) {
        if (inGrid(x, y)) grid[x][y].clear();
    };

    int pointX = 0, pointY = 0;
    if (motorX == -1) { // motor on the top or bottom side
        if (rng.seededRandom(0, 1) == 1) {
            pointX = 1;
            motorX = minLength;
        } else {
            motorX = maxLength - 1;
            pointX = -1;
        }
    } else if (motorY == -1) { // motor on the left or right side
        if (rng.seededRandom(0, 1) == 1) {
            motorY = minLength;
            pointY = 1;
        } else {
            motorY = maxLength - 1;
            pointY = -1;
        }
    }
    int x = motorX, y = motorY;
    if (inGrid(x, y)) grid[x][y] = "motor";

    const int numRows = std::min(3, thickness - 1);
    const int maxL = maxLength - minLength - 1;
    if (maxL < 1) return;
    int oldSt = 0, oldEnd = 0, end = 0, maxEnd = 0;
    std::vector<std::pair<std::pair<int, int>, int>> potentialKnives; // (pos, end)

    for (int r = 0; r < numRows; r++) {
        x += moveX;
        y += moveY;
        int length = (int)rng.seededRandom(1, maxL);
        int st = 0;
        if (r > 0) {
            st = (int)rng.seededRandom(0, maxL - 1);
            end = (int)rng.seededRandom(st + 1, maxL);
            if (st < oldSt && end <= oldSt) end = oldSt + 1;
            else if (st >= oldEnd && end > oldEnd) st = oldEnd - 1;
            if (st < 0) st = 0;
            length = end - st;
            oldSt = st;
            oldEnd = end;
            if (end > maxEnd) maxEnd = end;
            if (pointX != 0) x = pointX == 1 ? motorX + st : motorX - st;
            else y = pointY == 1 ? motorY + st : motorY - st;
        } else {
            oldSt = 0;
            oldEnd = length;
            end = length;
            if (end > maxEnd) maxEnd = end;
        }
        for (int i = 0; i < length; i++) {
            if (inGrid(x, y)) grid[x][y] = "wall";
            if (r == numRows - 1) outermostBlocks.push_back({x + moveX, y + moveY});
            x += pointX;
            y += pointY;
        }
        if (inGrid(x, y)) grid[x][y] = "knife";
        potentialKnives.push_back({{x, y}, end});
    }

    // Remove some knives further back.
    if (maxEnd > 0) {
        for (auto& k : potentialKnives) {
            double roll = rng.seededRandomDouble(0, 1);
            double p = (double)rng.seededRandom(0, (double)(maxEnd - k.second) / (double)maxEnd);
            if (roll < p) clearCell(k.first.first, k.first.second);
        }
    }
}

static int isWallCell(const std::vector<std::vector<std::string>>& grid, int x, int y) {
    int size = (int)grid.size();
    if (x < 0 || y < 0 || x >= size || y >= size) return 0;
    return grid[x][y] == "wall" ? 1 : 0;
}

EnemyTemplate designEnemyMotor(Rng& rng) {
    const int maxMotWidth = MAX_MOT_WIDTH;
    int coreX = (int)rng.seededRandom(2, NUM_SPEEDS);
    int coreY = (int)rng.seededRandom(2, NUM_SPEEDS);

    int topY = 0, leftX = 0, rightX = 0, bottomY = 0;
    std::vector<std::pair<int, int>> outermostBlocks;

    if (rng.seededRandom(0, 1) == 1) topY = (int)rng.seededRandom(2, maxMotWidth);
    if (rng.seededRandom(0, 1) == 1) leftX = (int)rng.seededRandom(2, maxMotWidth);
    if (rng.seededRandom(0, 1) == 1) rightX = (int)rng.seededRandom(2, maxMotWidth);
    if (rng.seededRandom(0, 1) == 1) bottomY = (int)rng.seededRandom(2, maxMotWidth);

    if (topY == 0 && leftX == 0 && rightX == 0 && bottomY == 0) {
        int side = (int)rng.seededRandom(1, 4);
        if (side == 1) topY = (int)rng.seededRandom(2, maxMotWidth);
        else if (side == 2) leftX = (int)rng.seededRandom(2, maxMotWidth);
        else if (side == 3) rightX = (int)rng.seededRandom(2, maxMotWidth);
        else bottomY = (int)rng.seededRandom(2, maxMotWidth);
    }

    int width = coreX + rightX + leftX;
    int height = coreY + topY + bottomY;
    int size = std::max(width, height);
    std::vector<std::vector<std::string>> g(size, std::vector<std::string>(size));

    int w = coreX + rightX + leftX;
    int h = coreY + topY + bottomY;
    if (topY > 0) designMotorPart(rng, g, 0, -1, -1, topY - 1, leftX, w - rightX, topY, outermostBlocks);
    if (bottomY > 0) designMotorPart(rng, g, 0, 1, -1, h - bottomY, leftX, w - rightX, bottomY, outermostBlocks);
    if (leftX > 0) designMotorPart(rng, g, -1, 0, leftX - 1, -1, topY, h - bottomY, leftX, outermostBlocks);
    if (rightX > 0) designMotorPart(rng, g, 1, 0, w - rightX, -1, topY, h - bottomY, rightX, outermostBlocks);

    // Fill the core.
    std::vector<std::pair<int, int>> gridSquares;
    for (int x = 0; x < coreX; x++) {
        for (int y = 0; y < coreY; y++) {
            int gx = x + leftX, gy = y + topY;
            if (gx < size && gy < size) {
                g[gx][gy] = "wall";
                gridSquares.push_back({gx, gy});
            }
            if (topY == 0 && y == 0) outermostBlocks.push_back({gx, -1});
            if (bottomY == 0 && y == coreY - 1) outermostBlocks.push_back({gx, coreY + topY});
            if (leftX == 0 && x == 0) outermostBlocks.push_back({-1, gy});
            if (rightX == 0 && x == coreX - 1) outermostBlocks.push_back({coreX + leftX, gy});
        }
    }

    // Heart: prefer a square with many wall neighbours.
    int heartX = leftX, heartY = topY;
    if (!gridSquares.empty()) {
        int ind = (int)rng.seededRandom(0, (double)gridSquares.size() - 1);
        if (ind < 0 || ind >= (int)gridSquares.size()) ind = 0;
        heartX = gridSquares[ind].first;
        heartY = gridSquares[ind].second;
        gridSquares.erase(gridSquares.begin() + ind);
        auto central = [&](int hx, int hy) {
            return isWallCell(g, hx - 1, hy) + isWallCell(g, hx - 1, hy - 1) + isWallCell(g, hx, hy - 1) +
                   isWallCell(g, hx + 1, hy + 1) + isWallCell(g, hx + 1, hy) + isWallCell(g, hx, hy + 1) +
                   isWallCell(g, hx - 1, hy + 1) + isWallCell(g, hx + 1, hy - 1);
        };
        int c = central(heartX, heartY);
        int guard = 0;
        while (rng.seededRandom(0, 1) < (c / 8.0) && !gridSquares.empty() && guard++ < 100) {
            int ind2 = 0;
            if (gridSquares.size() > 1) ind2 = (int)rng.seededRandom(0, (double)gridSquares.size() - 1);
            if (ind2 < 0 || ind2 >= (int)gridSquares.size()) ind2 = 0;
            heartX = gridSquares[ind2].first;
            heartY = gridSquares[ind2].second;
            gridSquares.erase(gridSquares.begin() + ind2);
            c = central(heartX, heartY);
        }
    }
    EnemyTemplate out;
    g[heartX][heartY] = "heart";

    // Add extra knives in a one-cell border around the design.
    int newSize = size + 2;
    std::vector<std::vector<std::string>> ng(newSize, std::vector<std::string>(newSize));
    for (int x = 1; x < newSize - 1; x++)
        for (int y = 1; y < newSize - 1; y++) ng[x][y] = g[x - 1][y - 1];
    int numKnives = (int)rng.seededRandom(0, 5);
    for (int i = 0; i < numKnives && !outermostBlocks.empty(); i++) {
        int ind = (int)rng.seededRandom(0, (double)outermostBlocks.size() - 1);
        if (ind < 0 || ind >= (int)outermostBlocks.size()) ind = 0;
        auto pos = outermostBlocks[ind];
        outermostBlocks.erase(outermostBlocks.begin() + ind);
        int kx = pos.first + 1, ky = pos.second + 1;
        if (kx >= 0 && ky >= 0 && kx < newSize && ky < newSize) ng[kx][ky] = "knife";
    }
    out.cells = ng;
    out.heartX = heartX + 1;
    out.heartY = heartY + 1;
    return out;
}

// ---------------------------------------------------------------------------
// Landscape
// ---------------------------------------------------------------------------

static const int PLAYER_START_SIZE = 5;
static const int PADDING = 3;
static const int ENEMY_ATTEMPTS = 50;
static const int OBJ_ATTEMPTS = 10;

static bool isInitial(long long seed, double globalSeed, long long startSeed, double startGlobalSeed) {
    return seed == startSeed && globalSeed == startGlobalSeed;
}

namespace {

struct Builder {
    Landscape L;
    Rng rng;
    long long startSeed;
    double startGlobalSeed;

    int enemySize = 0;
    double minCompactSize = 13, maxCompactSize = 50;
    double minTubeLength = 10, maxTubeLength = 30, minTubeWidth = 5, maxTubeWidth = 10;
    double minSquat = 10, maxSquat = 20;
    double maxTotalSize = 70 * 70;

    bool initial() const { return isInitial(L.seed, L.globalSeed, startSeed, startGlobalSeed); }

    bool overlapEnemies(int x, int y) const {
        for (size_t i = 0; i < L.enemyXs.size(); i++)
            if (std::abs(x - L.enemyXs[i]) < PLAYER_START_SIZE &&
                std::abs(y - L.enemyYs[i]) < PLAYER_START_SIZE)
                return true;
        return false;
    }

    bool overlapOtherStairs(int sx, int sy) const {
        for (const Stair& s : L.stairs) {
            if (((std::abs(sx - (s.x + 2)) < 3) || (std::abs(s.x - (sx + 2)) < 3)) &&
                ((std::abs(sy - (s.y + 2)) < 3) || (std::abs(s.y - (sy + 2)) < 3)))
                return true;
        }
        return false;
    }

    void drawInGrid(int left, int top, int width, int height, std::vector<std::vector<int>>& g) {
        for (int x = left; x < left + width; x++)
            for (int y = top; y < top + height; y++)
                if (x >= 0 && y >= 0 && x < (int)g.size() && y < (int)g[0].size()) g[x][y] = 1;
    }

    bool checkNoiseSquare(int x, int y, int sw, int sh) const {
        // player
        if (std::abs((L.playerX + (int)std::lround(PLAYER_START_SIZE / 2.0)) - (x + (int)std::lround(sw / 2.0))) <
                ((int)std::lround(PLAYER_START_SIZE / 2.0) + (int)std::lround(sw / 2.0)) &&
            std::abs((L.playerY + (int)std::lround(PLAYER_START_SIZE / 2.0)) - (y + (int)std::lround(sh / 2.0))) <
                ((int)std::lround(PLAYER_START_SIZE / 2.0) + (int)std::lround(sh / 2.0)))
            return false;
        // enemies
        for (size_t i = 0; i < L.enemyXs.size(); i++) {
            if (std::abs((L.enemyXs[i] + (int)std::lround(enemySize / 2.0)) - (x + (int)std::lround(sw / 2.0))) <
                    ((int)std::lround(enemySize / 2.0) + (int)std::lround(sw / 2.0)) &&
                std::abs((L.enemyYs[i] + (int)std::lround(enemySize / 2.0)) - (y + (int)std::lround(sh / 2.0))) <
                    ((int)std::lround(enemySize / 2.0) + (int)std::lround(sh / 2.0)))
                return false;
        }
        // stairs
        for (const Stair& s : L.stairs) {
            if (std::abs((s.x + 1) - (x + (int)std::lround(sw / 2.0))) <
                    ((int)std::lround(PLAYER_START_SIZE / 2.0) + (int)std::lround(sw / 2.0)) &&
                std::abs((s.y + 1) - (y + (int)std::lround(sh / 2.0))) <
                    ((int)std::lround(PLAYER_START_SIZE / 2.0) + (int)std::lround(sh / 2.0)))
                return false;
        }
        // spanning whole width or height of areas
        for (const Area& a : L.areas) {
            int right = a.left + a.width;
            int bottom = a.top + a.height;
            if (x < right && x + sw > a.left && y < bottom && y + sh > a.top) {
                int overlapX = 0, overlapY = 0;
                if (x < a.left) overlapX = a.left - x;
                else if (x + sw > right) overlapX = x + sw - right;
                if (y < a.top) overlapY = a.top - y;
                else if (y + sh > bottom) overlapY = y + sh - bottom;
                if ((sw - overlapX) > a.width - PLAYER_START_SIZE) return false;
                if ((sh - overlapY) > a.height - PLAYER_START_SIZE) return false;
            }
        }
        return true;
    }

    void addNoise(int width, int height) {
        int numNoise = (int)rng.seededRandom(10, 30);
        for (int i = 0; i < numNoise; i++) {
            int num1s = 0, count = 0;
            int squareWidth = 1, squareHeight = 1, left = 1, top = 1, num0s = 0;
            while (num1s == 0 && count < 5) {
                squareWidth = (int)rng.seededRandom(1, 5);
                squareHeight = (int)rng.seededRandom(1, 5);
                left = (int)rng.seededRandom(1, width - squareWidth - 2);
                top = (int)rng.seededRandom(1, height - squareHeight - 2);
                int right = left + squareWidth;
                int bottom = top + squareHeight;
                num0s = 0;
                num1s = 0;
                for (int x = left; x <= right; x++)
                    for (int y = top; y <= bottom; y++)
                        if (L.cell(x, y) == 1) num1s++;
                        else num0s++;
                count += 1;
            }
            left = std::max(0, left);
            top = std::max(0, top);
            if (left + squareWidth >= width) continue;
            if (top + squareHeight >= height) continue;
            if (checkNoiseSquare(left, top, squareWidth, squareHeight)) {
                double ratio = (double)num1s / (double)(num1s + num0s);
                int newVal = (rng.seededRandomDouble(0, 1) > ratio) ? 1 : 0;
                for (int x = left; x <= left + squareWidth; x++)
                    for (int y = top; y <= top + squareHeight; y++)
                        if (L.inBounds(x, y)) L.map[x][y] = newVal;
            }
        }
    }

    void setupStairs(int num) {
        for (int i = 0; i < num; i++) {
            int stairX = -1, stairY = -1;
            int guard = 0;
            while ((stairX < 0 || overlapEnemies(stairX, stairY) || overlapOtherStairs(stairX, stairY)) &&
                   guard++ < 500) {
                int which = (int)rng.seededRandomDouble(0, (double)L.areas.size());
                if (which < 0) which = 0;
                if (which >= (int)L.areas.size()) which = (int)L.areas.size() - 1;
                const Area& a = L.areas[which];
                stairX = (int)rng.seededRandom(a.left, a.left + a.width - 2);
                stairY = (int)rng.seededRandom(a.top, a.top + a.height - 2);
            }
            if (stairX < 0 || !L.inBounds(stairX, stairY)) continue;

            Stair s;
            s.x = stairX;
            s.y = stairY;
            size_t idx = L.stairs.size();
            if (L.hasReturn && idx < L.stairDests.size() && L.stairDests[idx].first != 0) {
                s.hasReturn = true;
                s.returnSeed = L.stairDests[idx].first;
                s.returnGlobalSeed = L.stairDests[idx].second;
                s.destSeed = s.returnSeed;
                s.destGlobalSeed = s.returnGlobalSeed;
                s.destStairIndex = L.backStairIndex;
            } else if (L.hasReturn && idx == 0) {
                // First stair of a destination arena leads back to the arena we came from.
                s.hasReturn = true;
                s.returnSeed = L.returnSeed;
                s.returnGlobalSeed = L.returnGlobalSeed;
                s.destSeed = s.returnSeed;
                s.destGlobalSeed = s.returnGlobalSeed;
                s.destStairIndex = L.backStairIndex;
                // Remember so other stairs do not also point back.
                L.stairDests.resize(std::max<size_t>(L.stairDests.size(), 1));
                L.stairDests[0] = {s.returnSeed, s.returnGlobalSeed};
            } else {
                long long destSeed = (long long)rng.seededRandom(1000000, 2000000);
                double destGlobalSeed = rng.seededRandomDouble(0, 1);
                if (idx < L.stairDests.size() && L.stairDests[idx].first != 0) {
                    destSeed = L.stairDests[idx].first;
                    destGlobalSeed = L.stairDests[idx].second;
                    rng.seededRandom(1, 3); // same extra call as the original
                } else {
                    if (L.stairDests.size() <= idx) L.stairDests.resize(idx + 1, {0, 0.0});
                    L.stairDests[idx] = {destSeed, destGlobalSeed};
                }
                s.destSeed = destSeed;
                s.destGlobalSeed = destGlobalSeed;
                s.hasReturn = false;
                s.destStairIndex = 0;
            }
            L.stairs.push_back(s);
        }
    }

    void compact(int numEnemies) {
        int height = (int)rng.seededRandom(minCompactSize, maxCompactSize);
        int width = (int)rng.seededRandom(minCompactSize, maxCompactSize);
        int left = (int)rng.seededRandom(1, PADDING);
        int top = (int)rng.seededRandom(1, PADDING);
        int gw = width + left + (int)rng.seededRandom(1, PADDING);
        int gh = height + top + (int)rng.seededRandom(1, PADDING);

        L.map.assign(gw, std::vector<int>(gh, 0));
        Area area{left, top, width, height};
        L.areas.push_back(area);
        L.areasAndNoise.push_back({area.left, area.top, area.left + area.width, area.top + area.height, true});
        L.enemyAreas.push_back(area);
        drawInGrid(left, top, width, height, L.map);

        if (initial()) {
            L.playerX = (int)std::lround(rng.seededRandom(0, 1) * width);
            L.playerY = (int)std::lround(rng.seededRandom(0, 1) * height);
            if (L.playerX > 0) L.playerX -= (PLAYER_START_SIZE + (int)rng.seededRandom(0, 3));
            else L.playerX += (int)rng.seededRandom(0, 3);
            if (L.playerY > 0) L.playerY -= (PLAYER_START_SIZE + (int)rng.seededRandom(0, 3));
            else L.playerY += (int)rng.seededRandom(0, 3);
            L.playerX += left;
            L.playerY += top;
            L.playerX = std::max(left, std::min(L.playerX, left + width - 1));
            L.playerY = std::max(top, std::min(L.playerY, top + height - 1));
        }

        for (int i = 0; i < numEnemies; i++) {
            int ex = (int)rng.seededRandom(left, left + width - enemySize);
            int ey = (int)rng.seededRandom(top, top + height - enemySize);
            int e = 0;
            while (((initial() && std::abs(ex - L.playerX) < PLAYER_START_SIZE &&
                     std::abs(ey - L.playerY) < PLAYER_START_SIZE) ||
                    overlapEnemies(ex, ey)) &&
                   e < ENEMY_ATTEMPTS) {
                ex = (int)rng.seededRandom(left, left + width - enemySize);
                ey = (int)rng.seededRandom(top, top + height - enemySize);
                e++;
            }
            L.enemyXs.push_back(ex);
            L.enemyYs.push_back(ey);
            L.enemyAreas.push_back(area);
        }
        setupStairs((int)L.stairs.size()); // no-op; stairs are set up by caller
    }

    // Simplified tubular world: a chain of rectangular rooms, alternating
    // orientation, shrunk into a compact grid.
    void tubular(int numEnemies) {
        struct Room { int left = 0, top = 0, width = 0, height = 0; int type = 0; }; // 0 squat, 1 vertical, 2 horizontal
        std::vector<Room> rooms;
        Rng save = rng;
        int minX = 0, maxX = 0, minY = 0, maxY = 0;

        bool built = false;
        for (int attempt = 0; attempt < 30 && !built; attempt++) {
            rng = save;
            rooms.clear();
            int numAreas = (int)rng.seededRandom(2, 5);
            int prevType = -1;
            for (int i = 0; i < numAreas; i++) {
                int type;
                if (prevType == -1) type = (int)rng.seededRandom(0, 2); // 0 squat, 1 vertical, 2 horizontal
                else {
                    int r = (int)rng.seededRandom(0, 1);
                    if (prevType == 0) type = r == 0 ? 1 : 2;
                    else if (prevType == 1) type = r == 0 ? 2 : 0;
                    else type = r == 0 ? 1 : 0;
                }
                int w, h;
                if (type == 1) {
                    w = (int)rng.seededRandom(minTubeWidth, maxTubeWidth);
                    h = (int)rng.seededRandom(w * 2, maxTubeLength);
                } else if (type == 2) {
                    h = (int)rng.seededRandom(minTubeWidth, maxTubeWidth);
                    w = (int)rng.seededRandom(h * 2, maxTubeLength);
                } else {
                    w = h = (int)rng.seededRandom(minSquat, maxSquat);
                }
                Room r2;
                r2.width = std::max(3, w);
                r2.height = std::max(3, h);
                r2.type = type;
                if (rooms.empty()) {
                    r2.left = 0;
                    r2.top = 0;
                } else {
                    const Room& p = rooms.back();
                    int side = 0; // 0 left, 1 right, 2 top, 3 bottom
                    if (type == 1) side = (int)rng.seededRandom(0, 1) == 0 ? 2 : 3;
                    else if (type == 2) side = (int)rng.seededRandom(0, 1) == 0 ? 0 : 1;
                    else side = (int)rng.seededRandom(0, 3);
                    if (side == 0) {
                        r2.left = p.left - r2.width;
                        int lo = -(r2.height - 1), hi = p.height - 1;
                        if (hi < lo) std::swap(lo, hi);
                        r2.top = p.top + (int)rng.seededRandom(lo, hi);
                    } else if (side == 1) {
                        r2.left = p.left + p.width;
                        int lo = -(r2.height - 1), hi = p.height - 1;
                        if (hi < lo) std::swap(lo, hi);
                        r2.top = p.top + (int)rng.seededRandom(lo, hi);
                    } else if (side == 2) {
                        r2.top = p.top - r2.height;
                        int lo = -(r2.width - 1), hi = p.width - 1;
                        if (hi < lo) std::swap(lo, hi);
                        r2.left = p.left + (int)rng.seededRandom(lo, hi);
                    } else {
                        r2.top = p.top + p.height;
                        int lo = -(r2.width - 1), hi = p.width - 1;
                        if (hi < lo) std::swap(lo, hi);
                        r2.left = p.left + (int)rng.seededRandom(lo, hi);
                    }
                }
                rooms.push_back(r2);
                prevType = type;
            }
            minX = rooms[0].left; maxX = rooms[0].left + rooms[0].width;
            minY = rooms[0].top; maxY = rooms[0].top + rooms[0].height;
            for (const Room& r : rooms) {
                minX = std::min(minX, r.left);
                maxX = std::max(maxX, r.left + r.width);
                minY = std::min(minY, r.top);
                maxY = std::max(maxY, r.top + r.height);
            }
            if ((double)(maxX - minX) * (double)(maxY - minY) <= maxTotalSize) built = true;
        }

        int gw = maxX - minX + 2;
        int gh = maxY - minY + 2;
        gw = std::max(gw, 8);
        gh = std::max(gh, 8);
        L.map.assign(gw, std::vector<int>(gh, 0));
        int ox = 1 - minX, oy = 1 - minY;

        for (Room& r : rooms) {
            r.left += ox;
            r.top += oy;
            Area a{r.left, r.top, r.width, r.height};
            L.areas.push_back(a);
            L.areasAndNoise.push_back({a.left, a.top, a.left + a.width, a.top + a.height, true});
            drawInGrid(a.left, a.top, a.width, a.height, L.map);
        }
        // Clamp rooms to the grid.
        for (const Room& r : rooms) {
            for (int x = r.left; x < r.left + r.width && x < gw; x++)
                for (int y = r.top; y < r.top + r.height && y < gh; y++)
                    if (x >= 0 && y >= 0) L.map[x][y] = 1;
        }

        if (initial()) {
            const Area& a = L.areas[0];
            L.playerX = (int)rng.seededRandom(a.left, a.left + std::max(1, a.width - PLAYER_START_SIZE));
            L.playerY = (int)rng.seededRandom(a.top, a.top + std::max(1, a.height - PLAYER_START_SIZE));
        }

        for (int i = 0; i < numEnemies; i++) {
            int ex = -1, ey = -1;
            int e = 0;
            while ((ex < 0 || overlapEnemies(ex, ey) ||
                    (initial() && std::abs(ex - L.playerX) < enemySize &&
                     std::abs(ey - L.playerY) < enemySize)) &&
                   e < ENEMY_ATTEMPTS) {
                int which = (int)rng.seededRandom(0, (double)L.areas.size() - 1);
                if (which < 0 || which >= (int)L.areas.size()) which = 0;
                const Area& a = L.areas[which];
                ex = (int)rng.seededRandom(a.left, a.left + std::max(1, a.width - enemySize));
                ey = (int)rng.seededRandom(a.top, a.top + std::max(1, a.height - enemySize));
                e++;
            }
            if (ex < 0) { ex = 1; ey = 1; }
            ex = std::max(0, std::min(ex, gw - 1));
            ey = std::max(0, std::min(ey, gh - 1));
            L.enemyXs.push_back(ex);
            L.enemyYs.push_back(ey);
            L.enemyAreas.push_back(L.areas[0]);
        }
    }
};

} // namespace

Landscape buildLandscape(long long seed, double globalSeed, long long startSeed,
                         double startGlobalSeed, bool hasReturn, long long returnSeed,
                         double returnGlobalSeed,
                         std::vector<std::pair<long long, double>> stairDests, int backStairIndex) {
    Builder b;
    b.L.seed = seed;
    b.L.globalSeed = globalSeed;
    b.L.hasReturn = hasReturn;
    b.L.returnSeed = returnSeed;
    b.L.returnGlobalSeed = returnGlobalSeed;
    b.L.backStairIndex = backStairIndex;
    b.L.stairDests = std::move(stairDests);
    b.startSeed = startSeed;
    b.startGlobalSeed = startGlobalSeed;

    b.rng.seed = seed + globalSeed;
    int numEnemies = (int)b.rng.seededRandom(1, 3); // number of spawn sites
    int rndVal = (int)b.rng.seededRandom(0, 20);
    if (hasReturn) rndVal = (int)b.rng.seededRandom(0, 5);
    int numStairs = 0;
    if (rndVal <= 3 || b.initial()) numStairs = 1;
    else if (rndVal == 4) numStairs = 2;
    else if (rndVal == 5) numStairs = 3;

    // Enemy design.
    if (b.initial()) {
        EnemyTemplate t = designEnemy(b.rng, false, "");
        b.L.enemyGrid = t.cells;
        b.L.enemyGridHeartX = t.heartX;
        b.L.enemyGridHeartY = t.heartY;
    } else {
        // Same probabilities as landscape.js: plain 0.5, motor 0.7, springs 0.8, blinder 0.83,
        // scrambler 0.86, ladder 0.9, crystal 1.0.
        double prob = b.rng.seededRandomDouble(0, 1);
        EnemyTemplate t;
        if (prob < 0.5) t = designEnemy(b.rng, false, "");
        else if (prob < 0.7) t = designEnemyMotor(b.rng);
        else if (prob < 0.8) t = designEnemy(b.rng, true, "");
        else if (prob < 0.83) t = designEnemy(b.rng, false, "blinder");
        else if (prob < 0.86) t = designEnemy(b.rng, false, "scrambler");
        else if (prob < 0.9) t = designEnemy(b.rng, false, "ladder");
        else t = designEnemy(b.rng, false, "crystal");
        b.L.enemyGrid = t.cells;
        b.L.enemyGridHeartX = t.heartX;
        b.L.enemyGridHeartY = t.heartY;
    }
    b.enemySize = (int)b.L.enemyGrid.size();
    if (b.enemySize <= 0) b.enemySize = 5;

    // Derived size constants.
    b.minCompactSize = b.enemySize + PLAYER_START_SIZE + 4;
    b.maxCompactSize = b.minCompactSize * 2.5;
    b.minTubeWidth = b.enemySize * 0.75;
    b.maxTubeWidth = b.enemySize * 1.5;
    b.minTubeLength = b.minTubeWidth * 2;
    b.maxTubeLength = b.maxTubeWidth * 3;
    b.minSquat = b.enemySize + 2;
    b.maxSquat = b.enemySize * 2.5;

    b.rng.seed = seed + globalSeed;
    bool compactWorld = b.rng.seededRandom(0, 1) == 0;
    if (compactWorld) b.compact(numEnemies);
    else b.tubular(numEnemies);

    int w = b.L.width();
    int h = b.L.height();
    b.addNoise(w, h);
    std::reverse(b.L.areasAndNoise.begin(), b.L.areasAndNoise.end());

    // Make sure the initial player spawn is on floor (noise can carve it over).
    if (b.initial()) {
        int px = b.L.playerX, py = b.L.playerY;
        for (int x = px - 1; x <= px + 1; x++)
            for (int y = py - 1; y <= py + 1; y++)
                if (b.L.inBounds(x, y)) b.L.map[x][y] = 1;
    }

    // Objective.
    static const char* objKeys[] = {"killThief", "arenaSprint", "motor", "ladder", "invisible", "starfish"};
    int numObj = (int)(sizeof(objKeys) / sizeof(objKeys[0]));
    int oi = (int)b.rng.seededRandom(0, numObj - 1);
    if (oi < 0 || oi >= numObj) oi = 0;
    b.L.obj = objKeys[oi];

    int att = 0;
    int objX = (int)b.rng.seededRandom(0, w - 1);
    int objY = (int)b.rng.seededRandom(0, h - 1);
    while (b.L.cell(objX, objY) != 1 && att < OBJ_ATTEMPTS) {
        objX = (int)b.rng.seededRandom(0, w - 1);
        objY = (int)b.rng.seededRandom(0, h - 1);
        att++;
    }
    b.L.objX = std::max(0, std::min(objX, w - 1));
    b.L.objY = std::max(0, std::min(objY, h - 1));

    // Stairs (needs areas and enemy spawns, so build them last).
    b.L.stairs.clear();
    b.setupStairs(numStairs);

    b.L.gridMade = true;
    return b.L;
}

} // namespace fr
