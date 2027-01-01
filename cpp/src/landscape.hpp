// Procedural arena generation (port of landscape.js).
#pragma once
#include "rng.hpp"
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace fr {

struct Area {
    int left = 0, top = 0, width = 0, height = 0;
};

struct Stair {
    int x = 0, y = 0;
    long long destSeed = 0;
    double destGlobalSeed = 0.0;
    int destStairIndex = 0;
    bool hasReturn = false;
    long long returnSeed = 0;
    double returnGlobalSeed = 0.0;
};

struct Landscape {
    long long seed = 0;
    double globalSeed = 0.0;

    int playerX = 0, playerY = 0;
    std::vector<std::vector<int>> map; // 1 = floor, 0 = wall

    std::vector<Area> areas;
    std::vector<Area> enemyAreas;
    struct NoiseBox { int minX = 0, minY = 0, maxX = 0, maxY = 0; bool hole = false; };
    std::vector<NoiseBox> areasAndNoise;

    std::vector<int> enemyXs, enemyYs;
    std::vector<Stair> stairs;
    std::vector<std::array<int, 3>> changedBlocks; // x, y, resistance

    std::vector<std::vector<std::string>> enemyGrid; // "" = empty
    int enemyGridHeartX = 0, enemyGridHeartY = 0;

    // "returnStair": this arena is the destination of another arena's stair.
    bool hasReturn = false;
    long long returnSeed = 0;
    double returnGlobalSeed = 0.0;
    int backStairIndex = 0;

    bool gridMade = false;

    std::vector<std::pair<long long, double>> stairDests;

    int objX = 0, objY = 0;
    std::string obj;

    int width() const { return map.empty() ? 0 : (int)map.size(); }
    int height() const { return map.empty() ? 0 : (int)map[0].size(); }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width() && y < height(); }
    int cell(int x, int y) const { return inBounds(x, y) ? map[x][y] : 0; }
};

// Enemy robot template used by the arena generator.
struct EnemyTemplate {
    std::vector<std::vector<std::string>> cells;
    int heartX = 0, heartY = 0;
};

EnemyTemplate designEnemy(Rng& rng, bool addSprings, const std::string& special);
EnemyTemplate designEnemyMotor(Rng& rng);

Landscape buildLandscape(long long seed, double globalSeed, long long startSeed,
                         double startGlobalSeed, bool hasReturn, long long returnSeed,
                         double returnGlobalSeed, std::vector<std::pair<long long, double>> stairDests,
                         int backStairIndex = 0);

} // namespace fr
