// Robot and landscape blocks. Stats follow blocks/blockConfig.js and the
// per-type setup functions in blocks/*.js.
#pragma once
#include <string>

namespace fr {

struct Robot;
struct Block;

constexpr int WALL_RESISTANCE = 3;
constexpr int SPECIAL_RESISTANCE = WALL_RESISTANCE * 3;          // 9
constexpr int VERY_SPECIAL_RESISTANCE = WALL_RESISTANCE * 4;     // 12
constexpr int OBSTACLE_RESISTANCE = WALL_RESISTANCE * 4;         // 12
constexpr int UBER_SPECIAL_RESISTANCE = WALL_RESISTANCE * 5;     // 15

constexpr int MAX_SPEED = 16; // initialInterval / minInt

struct Block {
    std::string type;        // "wall","heart","knife","motor","spring","fan",
                             // "ladder","crystal","blinder","scrambler","chain","obstacle"
    int x = 0, y = 0;        // robot-grid coords, or absolute arena coords when owner == nullptr

    Robot* owner = nullptr;
    bool collectable = false;
    bool projectile = false; // detached arm/weapon flying during a motor/spring shot

    // Being damaged.
    int resistance = WALL_RESISTANCE;
    int origStrength = WALL_RESISTANCE;
    int oldStrength = WALL_RESISTANCE;
    bool modified = false;   // took damage this move
    bool destroyed = false;  // already removed

    // Damaging others.
    int forwardStrength = 0;
    int sideStrength = 0;

    // Pointing (knives and other directional blocks).
    int pointX = 0;
    int pointY = 0;
    int secondPointX = 0;
    int secondPointY = 0;

    bool isBase = true;
    bool usePoints = false;
    bool isWeapon = false;
    bool isSpecial = false;
    bool isMagic = false;
    bool heart = false;

    int quantity = 1;        // springs stacked on one square
    int startingStrength = 1;
    int weaponStrength = 0;
    int origWeaponStrength = 0;
    int maxFlyDistance = 40;
    int flyAwayRetries = 1;

    Block* spring = nullptr; // spring this weapon belongs to
    Block* weapon = nullptr; // for a spring: the adjacent weapon it fires
};

inline Block* makeBlock(const std::string& type, Robot* owner, int x, int y) {
    Block* b = new Block();
    b->type = type;
    b->owner = owner;
    b->x = x;
    b->y = y;

    if (type == "heart") {
        b->heart = true;
        b->resistance = VERY_SPECIAL_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->startingStrength = 5;
    } else if (type == "knife") {
        b->usePoints = true;
        b->isWeapon = true;
        b->forwardStrength = 2;
        b->sideStrength = 1;
        b->startingStrength = 5;
        b->resistance = SPECIAL_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->isBase = false;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->weaponStrength = 1;
        b->origWeaponStrength = 1;
    } else if (type == "obstacle") {
        b->usePoints = true;
        b->isBase = false;
        b->resistance = OBSTACLE_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->startingStrength = 5;
    } else if (type == "motor") {
        b->isSpecial = true;
        b->isBase = false;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->resistance = VERY_SPECIAL_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->startingStrength = 5;
    } else if (type == "spring") {
        b->usePoints = true;
        b->quantity = 1;
        b->isSpecial = true;
        b->isBase = true;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->resistance = VERY_SPECIAL_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->startingStrength = 5;
    } else if (type == "fan") {
        b->usePoints = true;
        b->isSpecial = true;
        b->isBase = false;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->resistance = VERY_SPECIAL_RESISTANCE;
        b->origStrength = VERY_SPECIAL_RESISTANCE;
        b->oldStrength = VERY_SPECIAL_RESISTANCE;
    } else if (type == "ladder") {
        b->usePoints = true;
        b->isSpecial = true;
        b->isBase = false;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->resistance = UBER_SPECIAL_RESISTANCE;
        b->origStrength = UBER_SPECIAL_RESISTANCE;
        b->oldStrength = UBER_SPECIAL_RESISTANCE;
    } else if (type == "crystal") {
        b->resistance = UBER_SPECIAL_RESISTANCE;
        b->origStrength = UBER_SPECIAL_RESISTANCE;
        b->oldStrength = UBER_SPECIAL_RESISTANCE;
        b->flyAwayRetries = 5;
    } else if (type == "blinder" || type == "scrambler") {
        b->usePoints = true;
        b->isSpecial = true;
        b->isWeapon = true;
        b->isBase = true;
        b->isMagic = true;
        b->flyAwayRetries = 5;
        b->maxFlyDistance = 15;
        b->resistance = UBER_SPECIAL_RESISTANCE;
        b->origStrength = 5;
        b->oldStrength = 5;
        b->startingStrength = 5;
        b->weaponStrength = 10;
        b->origWeaponStrength = 10;
    } else if (type == "chain") {
        b->isSpecial = true;
        b->resistance = UBER_SPECIAL_RESISTANCE;
        b->origStrength = UBER_SPECIAL_RESISTANCE;
        b->oldStrength = UBER_SPECIAL_RESISTANCE;
    } else { // wall and anything unknown
        b->type = "wall";
        b->resistance = WALL_RESISTANCE;
        b->origStrength = WALL_RESISTANCE;
        b->oldStrength = WALL_RESISTANCE;
    }
    return b;
}

} // namespace fr
