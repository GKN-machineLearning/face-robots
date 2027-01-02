// Game state and rules (port of game.js, robots/*.js, blocks/*.js).
#pragma once
#include "landscape.hpp"
#include "robot.hpp"
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fr {

struct GameOptions {
    long long worldSeed = -1; // -1 = pick from clock
    bool noEnemy = false;
    double difficulty = 0.0;  // 0 easy .. 1 hard (kept as a flag for the AI)
};

struct Game {
    // Seeds.
    long long origSeed = 0;
    long long curSeed = 0;
    long long startSeed = 0;
    double startGlobalSeed = 0.0;
    double globalSeed = 0.0;
    static constexpr long long SEED_JUMP_X = 1000;
    static constexpr long long SEED_JUMP_Y = 1;

    // Arenas.
    std::map<long long, Landscape> nearWorld; // current universe, keyed by seed
    std::map<long long, Landscape> farWorld;  // universes reached through stairs, keyed by seed
    Landscape* land = nullptr;
    std::vector<std::vector<Block*>> gameGrid;
    int numPiecesX = 0, numPiecesY = 0;
    int collectableCount = 0;

    // Robots.
    Robot player;
    Robot enemy;
    bool enemyExists = false;
    bool noEnemyMode = false;
    double difficulty = 0.0;
    int enemyRespawnIn = 0;
    bool pendingEnemyKill = false;
    bool enemyKilledReal = false;
    bool pendingThief = false;
    bool pendingPlayerRestart = false;
    int scrambleOffset = 0;

    // Messages / HUD.
    std::string message;
    std::string messageColor = "green";
    int messageTimer = 0;
    std::string defaultMessage() const;
    void setMessage(const std::string& m, const std::string& color = "green", int ticks = 10);

    // Time.
    double gameTime = 0.0;
    double tickSeconds = 0.16;
    long long ticks = 0;
    bool paused = false;
    bool showHelp = false;
    bool testMode = false; // enemy frozen; T toggles, letters change the player's test shape
    std::string worldLabel() const;

    // Stairs.
    bool willGoDownStairs = false;

    // Objectives.
    std::string currentObjective = "killEnemy";
    bool objectiveDone = false;
    double objectiveStart = 0.0;
    double objectiveDoneTime = 0.0;
    int objectiveSchedule = -1; // ticks until next objective appears
    bool objMarkerActive = false;
    std::string objectiveText(const std::string& key) const;

    // Random for gameplay effects (not seeded with world seed).
    Rng fxRng;

    // Blocks kept alive but no longer used (references may still exist elsewhere).
    std::deque<Block*> garbage;

    // Record of a motor or spring arm slide, for graphical versions (the terminal ignores it).
    struct ArmSlide {
        Robot* owner = nullptr;
        int dx = 0, dy = 0;            // slide direction
        int steps = 0;                 // squares the arm reached at the far point
        std::vector<Block*> blocks;    // blocks that moved
        std::vector<int> homeX, homeY; // robot-grid cell of each block
        long long seq = 0;             // unique id of this slide
    };
    std::vector<ArmSlide> armSlides; // slides since the last tick (a front end may clear it)
    long long armSlideSeq = 0;

    // Record of a robot turn, for graphical versions (the terminal ignores it).
    struct TurnAnim {
        Robot* owner = nullptr;
        int rotation = 0; // +1 clockwise, -1 anticlockwise
        bool ok = true;   // false: no room to turn, the robot turns part way and back
        long long seq = 0; // unique id of this turn
    };
    std::vector<TurnAnim> turnAnims; // turns since the last tick (a front end may clear it)
    long long turnSeq = 0;

    // Record of a ladder climb, for graphical versions (the terminal ignores it).
    // The robot's grid is already flipped and moved when this is recorded; the front end
    // plays the flip from the old pose (fromHeartX/fromHeartY) to the new pose over one tick.
    struct ClimbAnim {
        Robot* owner = nullptr;
        int dirX = 0, dirY = 0;      // travel direction
        bool blocked = false;        // no room to climb: flip part way and back
        float partial = 0.9f;        // blocked climb: part of the way it flips (0.8..0.99)
        float fromHeartX = 0.0f, fromHeartY = 0.0f; // pre-climb heart center, in arena cells
        long long seq = 0;
    };
    std::vector<ClimbAnim> climbAnims; // climbs since the last tick (a front end may clear it)
    long long climbSeq = 0;

    // Record that the player came down the stairs into a new arena, for graphical versions
    // (the terminal ignores it). x/y are the center of the stairs the player came out of, in cells.
    struct StairArrival {
        float x = 0.0f, y = 0.0f;
        long long seq = 0;
    };
    StairArrival stairArrival;
    long long stairSeq = 0;

    Game();
    void newGame(const GameOptions& opt);

    // Arena handling.
    Landscape* getNearLandscape(long long seed, bool hasReturn = false, long long returnSeed = 0,
                                double returnGlobalSeed = 0.0, int backStairIndex = 0);
    void rebuildGameGrid();
    bool inArena(int x, int y) const { return x >= 0 && y >= 0 && x < numPiecesX && y < numPiecesY; }
    void enterArena(Landscape* L, bool spawnNewEnemy);
    void recordChanged(Block* obstacle);
    // Move to the next arena. Walking off the edge arrives just outside the new arena and keeps
    // moving into it. A ladder climb (viaLadder) lands inside the new arena and records the flip.
    void leaveArena(int dirX, int dirY, bool viaLadder = false, int ladderX = 0, int ladderY = 0);
    int findEntryCoord(Landscape& L, bool horizontalMove, bool fromHigh, int guess, int sizeAlong);
    void descendStairs();
    void restartAfterDeath();
    void spawnEnemy();
    void spawnThief();
    void makeThief(Robot& R);
    void thiefThink(Robot& T);
    void thiefPickTarget(Robot& T);
    void thiefTakeBlock(Robot& R, Block* c);
    bool preventEnemySpawn = false;

    // Robots.
    void addPlayer();
    bool occupied(Robot& R, int x, int y) const;
    Block* addPiece(Robot& R, int x, int y, const std::string& type, int quantity = 1);
    void recomputeBounds(Robot& R);
    void shrink(Robot& R);
    void calculatePoints(Robot& R);
    void setupWeapons(Robot& R);
    void updateGrid(Robot& R, bool clear);
    void updateSpeed(Robot& R);
    void rotateRobot(Robot& R, int rotation);
    void rotateBlockPoint(Block* b, int rotation);
    bool extractFromOverlap(Robot& R, int maxCount);
    void tryRotate(Robot& R, int rotation);
    void setMovement(Robot& R, int x, int y);
    void robotStep(Robot& R);
    bool tryClimb(Robot& R);
    void flipRobot(Robot& R, int dirX, int dirY);
    void motorArm(Robot& R, Block* motor, std::vector<Block*>& arm, int& dx, int& dy, int& steps);
    void enemyThink(Robot& E);
    bool hasKnifeDir(const Robot& R, int dx, int dy) const;
    int bestKnifeRotation(const Robot& R, int dx, int dy) const;
    static void rotatedDir(int& x, int& y, int rot);

    // Collisions and damage.
    bool checkCollision(Robot& R);
    void handleCollision(Robot& R, Block* myB, Block* otherB, std::vector<Block*>& modified,
                         std::vector<std::pair<Block*, Robot*>>& destroyed, std::vector<Block*>& collected);
    bool destroyedBy(Block* self, Block* other, bool otherPointsAtSelf, bool selfPointsAtOther,
                     std::vector<Block*>& modified,
                     std::vector<std::pair<Block*, Robot*>>& destroyed,
                     std::vector<Block*>& collected);
    bool strikeBlock(Block* attacker, int dx, int dy, Block* target);
    void destroyBlock(Block* b, bool explode);
    void killRobot(Robot& R, bool explode);
    void destroyDisconnected(Robot& R, bool explode);
    void flyAway(const Block* src, int ax, int ay);
    void collectBlock(Robot& R, Block* c);
    int addTestCollectables(); // test mode: scatter a few collectables near the player
    bool changeTestShape(const std::string& kind); // test mode: shape with a special block (L: fixed 3x3 with ladders)
    void toggleTestMode();
    void applyMagic(Block* magic, Block* otherB);
    bool connectedToHeart(Robot& R, int skipX, int skipY) const;

    // Inventory and edit mode.
    void addToInventory(Robot& R, const std::string& type);
    void removeInventoryAt(Robot& R, int index);
    void enterEdit(Robot& R);
    void leaveEdit(Robot& R);
    bool isAddable(const Robot& R, int gx, int gy) const;
    bool placeEditBlock(Robot& R, int gx, int gy);
    bool deleteEditBlock(Robot& R, int gx, int gy);
    void moveEditCursor(Robot& R, int dx, int dy);
    // Predicted pointing direction of a block added at (gx, gy), without changing the grid.
    void editPreviewPoint(const Robot& R, int gx, int gy, const std::string& type, int& outX, int& outY) const;

    // Specials.
    bool fireSelected(Robot& R);
    bool fireSpring(Robot& R, Block* spring);
    bool fireMotor(Robot& R, Block* motor);
    bool slideArm(Robot& R, std::vector<Block*> arm, int dx, int dy, int steps);

    // Objectives.
    void completeObjective();
    void nextObjectiveForArena();
    void checkObjectiveEvents(const std::string& event);

    // Main loop.
    void tick();
    int playerStepsPerTick() const;

    // Input.
    void inputMove(int dx, int dy);
    void inputRotate(int rot);
    void inputEditToggle();
    void inputConfirm();
    void inputDelete();
    void inputSelectInventory(int index);
    void inputNextMotor();
    void inputFire();
    void togglePause();
};

} // namespace fr
