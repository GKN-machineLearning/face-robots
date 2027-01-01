// A robot is an N x N grid of blocks placed at (myX, myY) in the arena.
#pragma once
#include "block.hpp"
#include <string>
#include <vector>

namespace fr {

struct Stair;

struct Robot {
    std::string kind;              // "player", "enemy" or "thief"
    bool isEnemy = false;
    bool isThief = false;
    bool alive = true;

    int gridSize = 0;
    std::vector<std::vector<Block*>> grid;
    int myX = 0, myY = 0;
    int minX = 0, maxX = 0, minY = 0, maxY = 0;
    int heartX = 0, heartY = 0;
    Block* heart = nullptr;

    int facing = 0;                // 0 left, 1 up, 2 right, 3 down
    int origFacing = 0;
    int movX = 0, movY = 0;

    // Input / pending state.
    int willRotate = 0;
    bool hasWillMove = false;
    int willMoveX = 0, willMoveY = 0;
    bool willStop = false;

    bool readyToMove = true;
    bool dead = false;
    bool born = true;
    bool justArrived = false;
    const Stair* stairsHere = nullptr;
    bool blockedByLandscape = false;
    bool jumpedBack = false;
    bool blocked = false;
    bool stuck = false;
    bool alreadyMagiced = false;

    int totalNumBlocks = 0;

    int fastSpeed_fixed = 1;
    int fasterSpeeds[4] = {0, 0, 0, 0}; // top, right, bottom, left
    bool changedDir = true;

    // Inventory (player).
    std::vector<std::string> invTypes;
    std::vector<int> invQuants;
    int selectedType = -1;         // index into invTypes

    // Specials.
    std::vector<Block*> weapons;
    std::vector<Block*> motors;
    std::vector<Block*> fans;
    int motorWillStart = -1;
    bool stoppedPressingMotor = false;
    int selectedMotorInd = 0;

    int blindTimer = 0;
    int scrambleTimer = 0;
    int hurtFlash = 0;
    std::string message;           // last message this robot produced

    // Edit mode.
    bool isEditing = false;
    int editCurX = 0, editCurY = 0;

    // Enemy AI state.
    int aiStrafeTicks = 0;
    int aiStrafeX = 0, aiStrafeY = 0;
    int aiThink = 0;
    int aiStuckTicks = 0;          // thief: ticks without getting closer to its target
    int aiBestDist = 1 << 30;      // thief: shortest distance reached for the current target
    bool aiGoingHome = false;      // thief: gave up on collectables and runs for the edge
    int aiMotorCooldown = 0;       // motor enemy: ticks until it may fire a motor again

    // Thief AI state.
    bool aiHasTarget = false;
    int aiTargetX = 0, aiTargetY = 0;
    double thiefPrefSpecial = 8.0;
    double thiefPrefKnife = 5.0;
};

} // namespace fr
