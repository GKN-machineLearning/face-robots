// Desktop drawing with raylib: the arena, the robots with the original sprites, and the HUD.
#pragma once
#include "game.hpp"
#include <raylib.h>
#include <map>
#include <string>
#include <vector>

namespace fr {

// Pixels per arena cell. 40 matches the browser game at its default zoom (32 cells across a 1280 px screen).
constexpr float TILE = 40.0f;

// Animation state for one frame, filled by the main loop so drawing can smooth motion between ticks.
struct AnimState {
    // Progress through the current tick: 0 = a tick just ran, 1 = the next tick is due.
    float alpha = 1.0f;
    // Old cell minus current cell for each robot. The robot draws at old + (new - old) * alpha.
    int playerFromDx = 0, playerFromDy = 0;
    int enemyFromDx = 0, enemyFromDy = 0;

    // A motor or spring arm that is sliding out and back.
    struct Arm {
        const Robot* owner = nullptr;
        int dx = 0, dy = 0;             // slide direction
        float offset = 0.0f;            // current distance from the home cells, in cells
        std::vector<const Block*> blocks;
        std::vector<int> homeX, homeY;  // robot-grid cell of each block
    };
    std::vector<Arm> arms;

    // A robot turn that is playing. First the robot turns over one tick, then the face spins back
    // upright over the next tick (the browser game does the same). A blocked turn wobbles.
    struct Turn {
        const Robot* owner = nullptr;
        int rotation = 0;                   // +1 clockwise, -1 anticlockwise
        bool ok = true;                     // false: blocked turn (small wobble and back)
        double t = 0.0;                     // seconds since the turn tick started
        float shiftX = 0.0f, shiftY = 0.0f; // old heart center minus new heart center, in cells
    };
    std::vector<Turn> turns;

    // The player takes the stairs. As in the browser game, the robot spins 5 full turns clockwise,
    // shrinks to 0.1 and slides to the stairs center. Then the arena changes and the robot spins
    // back up to full size out of the new stairs.
    struct Stair {
        const Robot* owner = nullptr;
        int phase = 0;                  // 0 = going down, 1 = coming up out of the new stairs
        float t = 0.0f;                 // seconds since this phase started
        float duration = 1.024f;        // browser stairDuration, in seconds
        float fromX = 0.0f, fromY = 0.0f; // start of the drawn heart center, world pixels
        float toX = 0.0f, toY = 0.0f;     // end of the drawn heart center, world pixels
    } stair;

    // The player climbs over a wall with a ladder. As in the browser game, the robot slides
    // along the travel direction and flips (mirrors) across the other axis over one tick.
    // A blocked climb flips part way toward the wall and back.
    struct Climb {
        const Robot* owner = nullptr;
        int dirX = 0, dirY = 0;                  // travel direction
        bool blocked = false;                    // no room: flip part way and back
        float partial = 0.9f;                    // blocked: part of the way it flips
        double t = 0.0;                          // seconds since the climb tick started
        float fromX = 0.0f, fromY = 0.0f;        // pre-climb heart center, world pixels
    } climb;

    // Mouse edit guide (edit mode): hover cell with an add ghost, a remove cross, an impossible
    // cross, or the exit icon on the heart.
    struct EditGuide {
        bool active = false;
        int gx = 0, gy = 0;          // robot-grid cell
        int mode = 0;                // 1 add ghost, 2 remove block, 3 impossible, 4 exit heart
        std::string type;            // addee type for the ghost
        int pointX = 0, pointY = 0;  // ghost pointing direction
    } edit;

    // Mouse motor guide: red box around a motor and its arm, motor highlighted.
    struct MotorGuide {
        bool active = false;
        bool locked = false;                     // clicked: strong highlight until the next tick
        bool isSpring = false;
        int motorX = 0, motorY = 0;              // robot-grid cell of the motor or spring
        std::vector<std::pair<int, int>> cells;  // robot-grid cells of the motor and its arm
    } motor;

    // Mouse instruction drawn over the arena: a grid line to move along, a spin arrow in
    // front of the player, or a small spin arrow at a corner.
    struct MouseGuide {
        int kind = 0;               // 0 none, 1 move line, 2 spin (front), 3 spin (corner)
        int dirX = 0, dirY = 0;     // line direction (kind 1) or facing direction (kind 2)
        int spinDir = 0;            // +1 clockwise, -1 anticlockwise (kind 2, 3)
        int spinTurns = 0;          // quarter turns (kind 3 can be 2)
        int cornerX = 0, cornerY = 0; // diagonal signs (kind 3)
        bool locked = false;        // clicked: strong highlight until the next tick
        float px = 0.0f, py = 0.0f; // drawn player heart center, world pixels
        float leftX = 0.0f, rightX = 0.0f, topY = 0.0f, bottomY = 0.0f; // drawn body bounds
    } mouse;
};

// Drawn center (world pixels) of a robot's heart cell, with slide and turn animation. The camera uses it.
void drawnHeartCenter(const Game& g, const AnimState& anim, const Robot& R, float& outX, float& outY);

// Clickable HUD buttons (test mode controls). Shared by the drawing code and the mouse handler.
struct UiButton {
    const char* id;
    Rectangle rect;
    const char* label;
};
std::vector<UiButton> uiButtons(const Game& g, int screenW);
// Top pixel of the bottom HUD panel (inventory, status, hints).
float hudPanelTop(const Game& g, int screenW, int screenH);
bool mouseOverUi(const Game& g, int screenW, int screenH, float mx, float my);
// Run the game action of a HUD button id (test mode and test shapes).
void pressUiButton(Game& g, const char* id);

struct GuiRenderer {
    std::map<std::string, Texture2D> tex;

    // Load every sprite from imagesDir (the repo's images/ folder, with a trailing slash).
    bool load(const std::string& imagesDir);
    void unload();

    const Texture2D* get(const std::string& id) const;

    // Draw the world and the HUD for one frame. camX/camY are the world pixel at the screen's top-left corner.
    void draw(const Game& g, const AnimState& anim, float camX, float camY, int screenW, int screenH);

private:
    void drawWorld(const Game& g, const AnimState& anim, float camX, float camY, int screenW, int screenH) const;
    void drawCell(const Block* b, float sx, float sy, float extraRotation = 0.0f, float scale = 1.0f,
                  bool flipX = false, bool flipY = false, float squashX = 1.0f, float squashY = 1.0f) const;
    void drawFace(const Game& g, const AnimState& anim, const Robot& R, float camX, float camY) const;
    void drawTurnedPlayer(const Robot& P, float cx, float cy, float ang, Color tint, int faceDir,
                          float faceRot) const;
    void drawHud(const Game& g, int screenW, int screenH) const;

    // Draw texture "id" centered at (cx, cy), scaled to w x h pixels, rotated clockwise by rotation degrees.
    void sprite(const std::string& id, float cx, float cy, float w, float h, float rotation = 0.0f,
                Color tint = WHITE, bool flipX = false, bool flipY = false) const;
    // Text with a black shadow, so it stays readable over the arena.
    static void label(const char* text, float x, float y, float size, Color color);
};

} // namespace fr
