// Face Robots - desktop version (raylib window). It reuses the game rules from ../cpp/src.
// Usage: facerobots [--seed N] [--no-enemy] [--difficulty 0..1] [--headless N]
#include "game.hpp"
#include "render_gui.hpp"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace fr;

// Testing settings: a slower tick makes the turn-based movement easier to watch, and enemies
// start off (use --enemy to turn them back on).
static constexpr double TEST_TICK_SECONDS = 0.32;

// One mouse instruction for the player: move along a line, spin in front, or spin at a corner.
struct MouseInstr {
    int kind = 0; // 0 none, 1 move line, 2 spin (front), 3 spin (corner)
    int dirX = 0, dirY = 0;   // line direction (kind 1) or facing direction (kind 2)
    int spinDir = 0;          // +1 clockwise, -1 anticlockwise
    int spinTurns = 0;        // quarter turns
    int cornerX = 0, cornerY = 0;
};

static bool applyKey(Game& g, int key) {
    switch (key) {
        case KEY_W: case KEY_UP: g.inputMove(0, -1); return true;
        case KEY_S: case KEY_DOWN: g.inputMove(0, 1); return true;
        case KEY_A: case KEY_LEFT: g.inputMove(-1, 0); return true;
        case KEY_D: case KEY_RIGHT: g.inputMove(1, 0); return true;
        case KEY_Q: g.inputRotate(-1); return true;
        case KEY_E: g.inputRotate(1); return true;
        case KEY_SPACE: g.inputEditToggle(); return true;
        case KEY_ENTER: case KEY_KP_ENTER: g.inputConfirm(); return true;
        case KEY_X: g.inputDelete(); return true;
        case KEY_TAB: g.inputNextMotor(); return true;
        case KEY_F: g.inputFire(); return true;
        case KEY_T: g.toggleTestMode(); return true;
        case KEY_M: g.changeTestShape("motor"); return true;
        case KEY_J: g.changeTestShape("spring"); return true;
        case KEY_B: g.changeTestShape("blinder"); return true;
        case KEY_R: g.changeTestShape("scrambler"); return true;
        case KEY_L: g.changeTestShape("ladder"); return true;
        case KEY_K: g.changeTestShape("crystal"); return true;
        case KEY_C: g.addTestCollectables(); return true;
        case KEY_P: g.togglePause(); return true;
        case KEY_H: case KEY_F1: g.showHelp = !g.showHelp; return true;
        case KEY_ESCAPE: g.showHelp = false; return true;
        default:
            if (key >= KEY_ONE && key <= KEY_NINE) { g.inputSelectInventory(key - KEY_ONE); return true; }
            if (key == KEY_ZERO) { g.inputSelectInventory(9); return true; }
            return false;
    }
}

static void printHelp() {
    std::printf(
        "Face Robots (desktop version, raylib)\n\n"
        "Options:\n"
        "  --seed N          Start in world N (default: from the clock)\n"
        "  --no-enemy        Do not spawn enemies (the default for testing)\n"
        "  --enemy           Spawn enemies (off by default for testing)\n"
        "  --difficulty D    Enemy difficulty 0..1 (default 0)\n"
        "  --headless N      Run N game ticks without a window, print a status line and exit\n"
        "  --help            Show this help\n\n"
        "Controls:\n"
        "  WASD or arrow keys  move (in edit mode: move the cursor)\n"
        "  Q / E               turn the robot anticlockwise / clockwise\n"
        "  Mouse hover + click  move along a highlighted line, or spin at an arrow\n"
        "  N                   restart in a new random world\n"
        "  Space               stop and toggle edit mode\n"
        "  Enter               take the stairs / place a block in edit mode\n"
        "  X                   delete the block under the cursor (edit mode)\n"
        "  1-9, 0              select an inventory block (edit mode)\n"
        "  Tab                 select next motor or spring\n"
        "  F                   fire the selected motor or spring\n"
        "  T                   test mode on/off (enemy frozen while on)\n"
        "  M                   test mode: new random shape with motors\n"
        "  J                   test mode: new random shape with springs\n"
        "  B                   test mode: new random shape with a blinder\n"
        "  R                   test mode: new random shape with a scrambler\n"
        "  L                   test mode: 3x3 shape with 1-4 ladders on its sides\n"
        "  K                   test mode: new random shape with crystal blocks\n"
        "  C                   test mode: add a few collectables around you\n"
        "  P                   pause\n"
        "  H  or  F1           show or hide the help panel\n"
        "  Esc                 close the help panel\n"
        "  F11                 toggle fullscreen\n"
        "  Close the window    quit\n");
}

#ifndef FR_REPO_IMAGES_DIR
#define FR_REPO_IMAGES_DIR "" // set by CMake to the repo's images/ folder
#endif

// Find the repo's images/ folder: next to the program, up to six levels up (Visual Studio builds
// under out/build/x64-Debug/desktop/...), in the current folder, or the repo folder this program
// was built from. Record every folder tried so a failure is easy to diagnose.
static std::string findImagesDir(std::vector<std::string>& tried) {
    std::string app = GetApplicationDirectory();
    if (!app.empty() && app.back() != '/' && app.back() != '\\') app += '/';
    std::vector<std::string> cands;
    std::string up = app;
    for (int i = 0; i < 7; i++) {
        cands.push_back(up + "images/");
        up += "../";
    }
    cands.push_back("images/");
    cands.push_back("../images/");
    cands.push_back("../../images/");
    std::string repo = FR_REPO_IMAGES_DIR;
    if (!repo.empty()) cands.push_back(repo + "/");
    for (const std::string& c : cands) {
        tried.push_back(c);
        std::string probe = c + "block.png";
        if (FileExists(probe.c_str())) return c;
    }
    return "";
}

int main(int argc, char** argv) {
    GameOptions opt;
    opt.noEnemy = true; // testing: enemies off unless --enemy is given
    bool headless = false;
    int headlessTicks = 0;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            printHelp();
            return 0;
        } else if (a == "--seed" && i + 1 < argc) {
            opt.worldSeed = std::atoll(argv[++i]);
        } else if (a == "--no-enemy") {
            opt.noEnemy = true;
        } else if (a == "--enemy") {
            opt.noEnemy = false;
        } else if (a == "--difficulty" && i + 1 < argc) {
            opt.difficulty = std::atof(argv[++i]);
        } else if (a == "--headless" && i + 1 < argc) {
            headless = true;
            headlessTicks = std::atoi(argv[++i]);
        } else {
            std::fprintf(stderr, "Unknown option: %s\n", a.c_str());
            printHelp();
            return 2;
        }
    }

    Game game;
    game.newGame(opt);
    game.tickSeconds = TEST_TICK_SECONDS;

    // No window: run some ticks and print a status line. Useful for quick checks.
    if (headless) {
        for (int t = 0; t < headlessTicks; t++) game.tick();
        std::printf("seed=%lld arena=%lld ticks=%lld time=%.1f player=(%d,%d) blocks=%d enemy=%d thief=%d message=\"%s\"\n",
                    game.origSeed, game.curSeed, game.ticks, game.gameTime, game.player.myX, game.player.myY,
                    game.player.totalNumBlocks, game.enemyExists ? 1 : 0,
                    (game.enemyExists && game.enemy.isThief) ? 1 : 0, game.message.c_str());
        return 0;
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 800, "Face Robots");
    SetWindowMinSize(960, 600);
    SetExitKey(KEY_NULL); // Esc must not close the window (it closes the help panel)
    SetTargetFPS(60);

    std::vector<std::string> tried;
    std::string dir = findImagesDir(tried);
    GuiRenderer renderer;
    if (dir.empty() || !renderer.load(dir)) {
        TraceLog(LOG_ERROR, "Face Robots: cannot load images/ from %s", dir.empty() ? "any known folder" : dir.c_str());
        std::fprintf(stderr, "Face Robots: cannot load images/.\n");
        std::fprintf(stderr, "Program folder: %s\n", GetApplicationDirectory());
        for (const std::string& c : tried) std::fprintf(stderr, "  tried %s\n", c.c_str());
        CloseWindow();
        return 1;
    }

    float camX = 0.0f, camY = 0.0f;
    bool camInit = false;
    double acc = 0.0;
    double last = GetTime();

    // Smooth drawing between ticks: robot positions slide from the old cell to the new cell, and
    // motor or spring arms slide out and back during one tick.
    AnimState anim;
    struct ArmTrack {
        AnimState::Arm arm;
        int steps = 0;
        double t = 0.0; // seconds since the slide started
    };
    std::vector<ArmTrack> arms;
    long long lastArmSeq = game.armSlideSeq;
    auto takeArmSlides = [&]() {
        for (const Game::ArmSlide& s : game.armSlides) {
            if (s.seq <= lastArmSeq) continue;
            lastArmSeq = s.seq;
            ArmTrack at;
            at.arm.owner = s.owner;
            at.arm.dx = s.dx;
            at.arm.dy = s.dy;
            at.arm.blocks.assign(s.blocks.begin(), s.blocks.end());
            at.arm.homeX = s.homeX;
            at.arm.homeY = s.homeY;
            at.steps = s.steps;
            arms.push_back(std::move(at));
        }
        game.armSlides.clear();
    };
    std::vector<AnimState::Turn> turns; // turns that are playing (robot turn, then face spin back)
    long long lastTurnSeq = game.turnSeq;
    long long lastClimbSeq = game.climbSeq;

    // A mouse click locks its instruction (and ignores keys and mouse moves) until the next tick.
    bool clickLocked = false;
    MouseInstr lockedInstr;
    // Direction of travel (the last direction the player moved). 0,0 at the start: only lines.
    int lastDirX = 0, lastDirY = 0;
    // Clicked line in edit mode: leave edit and move at the next tick.
    bool pendingEditExit = false;
    int pendingEditMoveX = 0, pendingEditMoveY = 0;
    // Clicked motor: stays strongly highlighted until the next tick.
    struct LockedMotor {
        bool active = false;
        int motorX = 0, motorY = 0;
        std::vector<std::pair<int, int>> cells;
    } lockedMotor;
    auto restartWorld = [&]() {
        GameOptions o;
        o.noEnemy = game.noEnemyMode;
        o.difficulty = game.difficulty;
        o.worldSeed = -1; // random new world
        game.newGame(o);
        game.tickSeconds = TEST_TICK_SECONDS;
        anim = AnimState();
        turns.clear();
        arms.clear();
        acc = 0.0;
        camInit = false;
        lastArmSeq = game.armSlideSeq;
        lastTurnSeq = game.turnSeq;
        lastClimbSeq = game.climbSeq;
        clickLocked = false;
        lastDirX = lastDirY = 0;
        pendingEditExit = false;
        lockedMotor = LockedMotor();
    };

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        // Keys do nothing while the player goes down the stairs or a click waits for its tick.
        int key = 0;
        while ((key = GetKeyPressed()) != 0) {
            if (anim.stair.owner || clickLocked) continue;
            if (key == KEY_N) {
                restartWorld();
                continue;
            }
            applyKey(game, key);
        }
        // A held move or turn key repeats at the OS key-repeat rate.
        static const int repeatKeys[] = {KEY_W, KEY_A, KEY_S, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
                                         KEY_Q, KEY_E};
        if (!anim.stair.owner && !clickLocked)
            for (int k : repeatKeys)
                if (IsKeyPressedRepeat(k)) applyKey(game, k);
        takeArmSlides(); // a player fire starts an arm slide now (not inside a tick)

        double now = GetTime();
        float dt = (float)(now - last);
        last = now;
        if (dt > 0.25f) dt = 0.25f;

        // Stairs: the player spins into the old stairs and shrinks, like the browser game. Then the
        // arena changes and the player spins back out of the new stairs. Ticks wait for the end.
        if (!anim.stair.owner && !game.paused && game.willGoDownStairs && game.player.stairsHere &&
            game.player.alive && !game.player.dead) {
            const Stair& s = *game.player.stairsHere;
            float inv = 1.0f - anim.alpha;
            anim.stair.owner = &game.player;
            anim.stair.phase = 0;
            anim.stair.t = 0.0f;
            // Start from the drawn heart center, so a robot that is still sliding does not jump.
            anim.stair.fromX = (game.player.myX + game.player.heartX + 0.5f + anim.playerFromDx * inv) * TILE;
            anim.stair.fromY = (game.player.myY + game.player.heartY + 0.5f + anim.playerFromDy * inv) * TILE;
            anim.stair.toX = (s.x + 1) * TILE;
            anim.stair.toY = (s.y + 1) * TILE;
            turns.erase(std::remove_if(turns.begin(), turns.end(),
                                       [&](const AnimState::Turn& t) { return t.owner == &game.player; }),
                        turns.end());
            if (anim.climb.owner == &game.player) anim.climb.owner = nullptr;
        }
        if (anim.stair.owner && !game.paused) {
            anim.stair.t += dt;
            if (anim.stair.t >= anim.stair.duration) {
                if (anim.stair.phase == 0) {
                    long long seqBefore = game.stairSeq;
                    game.descendStairs();
                    if (game.stairSeq != seqBefore) {
                        anim.stair.phase = 1;
                        anim.stair.t = 0.0f;
                        anim.stair.fromX = game.stairArrival.x * TILE;
                        anim.stair.fromY = game.stairArrival.y * TILE;
                        anim.stair.toX = (game.player.myX + game.player.heartX + 0.5f) * TILE;
                        anim.stair.toY = (game.player.myY + game.player.heartY + 0.5f) * TILE;
                        camInit = false; // the view jumps with the player to the new arena
                    } else {
                        anim.stair.owner = nullptr;
                    }
                } else {
                    anim.stair.owner = nullptr; // up again: play continues
                }
            }
        }
        bool stairBusy = anim.stair.owner != nullptr;

        if (stairBusy) {
            // The game waits while the player is on the stairs.
            acc = 0.0;
            anim.alpha = 1.0f;
            anim.playerFromDx = anim.playerFromDy = 0;
            anim.enemyFromDx = anim.enemyFromDy = 0;
        } else if (!game.paused) {
            acc += dt;
            int guard = 0;
            while (acc >= game.tickSeconds && guard++ < 8) {
                acc -= game.tickSeconds;
                int pOldX = game.player.myX, pOldY = game.player.myY;
                int pOldHX = game.player.heartX, pOldHY = game.player.heartY;
                int eOldX = game.enemy.myX, eOldY = game.enemy.myY;
                int eOldHX = game.enemy.heartX, eOldHY = game.enemy.heartY;
                bool eWas = game.enemyExists && !game.enemy.dead;
                long long seedBefore = game.curSeed;
                if (pendingEditExit) {
                    // A move line was clicked in edit mode: leave edit and move in this tick.
                    pendingEditExit = false;
                    if (game.player.isEditing) game.leaveEdit(game.player);
                    game.inputMove(pendingEditMoveX, pendingEditMoveY);
                }
                game.tick();
                clickLocked = false; // the clicked instruction ran in this tick
                lockedMotor.active = false; // the clicked motor ran in this tick
                takeArmSlides();

                // Turns that happened in this tick, with the old heart cell for the position shift.
                bool playerTurned = false, enemyTurned = false;
                for (const Game::TurnAnim& ta : game.turnAnims) {
                    if (ta.seq <= lastTurnSeq) continue;
                    lastTurnSeq = ta.seq;
                    AnimState::Turn tr;
                    tr.owner = ta.owner;
                    tr.rotation = ta.rotation;
                    tr.ok = ta.ok;
                    if (ta.ok && ta.owner == &game.player) {
                        tr.shiftX = (float)(pOldX + pOldHX - (game.player.myX + game.player.heartX));
                        tr.shiftY = (float)(pOldY + pOldHY - (game.player.myY + game.player.heartY));
                    } else if (ta.ok && ta.owner == &game.enemy && game.enemyExists) {
                        tr.shiftX = (float)(eOldX + eOldHX - (game.enemy.myX + game.enemy.heartX));
                        tr.shiftY = (float)(eOldY + eOldHY - (game.enemy.myY + game.enemy.heartY));
                    }
                    turns.erase(std::remove_if(turns.begin(), turns.end(),
                                               [&](const AnimState::Turn& t) { return t.owner == tr.owner; }),
                                turns.end());
                    turns.push_back(tr);
                    if (ta.owner == &game.player) playerTurned = true;
                    if (ta.owner == &game.enemy) enemyTurned = true;
                }
                game.turnAnims.clear();

                // Climb flips that happened in this tick (a blocked climb flips part way and back;
                // a climb into the next world flips from the new arena's edge to the landing spot).
                bool sameArena = seedBefore == game.curSeed;
                anim.climb.owner = nullptr;
                for (const Game::ClimbAnim& ca : game.climbAnims) {
                    if (ca.seq <= lastClimbSeq) continue;
                    lastClimbSeq = ca.seq;
                    anim.climb.owner = ca.owner;
                    anim.climb.dirX = ca.dirX;
                    anim.climb.dirY = ca.dirY;
                    anim.climb.blocked = ca.blocked;
                    anim.climb.partial = ca.partial;
                    anim.climb.t = 0.0;
                    anim.climb.fromX = ca.fromHeartX * TILE;
                    anim.climb.fromY = ca.fromHeartY * TILE;
                    turns.erase(std::remove_if(turns.begin(), turns.end(),
                                               [&](const AnimState::Turn& t) { return t.owner == ca.owner; }),
                                turns.end());
                }
                game.climbAnims.clear();
                if (!sameArena) camInit = false; // the view jumps with the player to the new arena

                // Save the old cell minus the new cell, so drawing can slide the robot into its new
                // cell. Fast robots (fans) move up to MAX_SPEED cells per tick and still slide smoothly.
                int dx = pOldX - game.player.myX, dy = pOldY - game.player.myY;
                bool okPlayer = sameArena && !playerTurned && std::abs(dx) <= MAX_SPEED &&
                                std::abs(dy) <= MAX_SPEED;
                anim.playerFromDx = okPlayer ? dx : 0;
                anim.playerFromDy = okPlayer ? dy : 0;
                int ex = eOldX - game.enemy.myX, ey = eOldY - game.enemy.myY;
                bool okEnemy = sameArena && !enemyTurned && eWas && game.enemyExists && !game.enemy.dead &&
                               game.enemy.born && std::abs(ex) <= 2 && std::abs(ey) <= 2;
                anim.enemyFromDx = okEnemy ? ex : 0;
                anim.enemyFromDy = okEnemy ? ey : 0;
            }
            anim.alpha = (float)std::min(1.0, acc / game.tickSeconds);
        } else {
            acc = 0.0;
            anim.alpha = 1.0f;
            anim.playerFromDx = anim.playerFromDy = 0;
            anim.enemyFromDx = anim.enemyFromDy = 0;
        }

        // Arms slide out to the far point and back over one tick (sine shape). Pausing freezes them.
        if (!game.paused) {
            for (ArmTrack& at : arms) at.t += dt;
            arms.erase(std::remove_if(arms.begin(), arms.end(),
                                      [&](const ArmTrack& at) { return at.t >= game.tickSeconds; }),
                       arms.end());
        }
        anim.arms.clear();
        for (const ArmTrack& at : arms) {
            AnimState::Arm arm = at.arm;
            double p = std::max(0.0, std::min(1.0, at.t / game.tickSeconds));
            arm.offset = (float)(at.steps * std::sin(3.14159265358979323846 * p));
            anim.arms.push_back(std::move(arm));
        }

        // Turns: the robot turns for one tick, then the face spins upright for one more tick.
        if (!game.paused) {
            for (AnimState::Turn& t : turns) t.t += dt;
            turns.erase(std::remove_if(turns.begin(), turns.end(),
                                       [&](const AnimState::Turn& t) {
                                           return t.t >= game.tickSeconds * (t.ok ? 2.0 : 1.0);
                                       }),
                        turns.end());
        }
        anim.turns = turns;

        // Climb flip plays over one tick. Pausing freezes it.
        if (anim.climb.owner && !game.paused) {
            anim.climb.t += dt;
            if (anim.climb.t >= game.tickSeconds) anim.climb.owner = nullptr;
        }

        // Camera: follow the player's drawn heart (or the edit cursor), keep the view inside the arena.
        int W = GetScreenWidth(), H = GetScreenHeight();
        float playH = (float)H - 140.0f; // the HUD panel covers the bottom of the screen
        if (playH < 200.0f) playH = (float)H * 0.6f;
        float fxc, fyc; // target point, in world pixels
        drawnHeartCenter(game, anim, game.player, fxc, fyc);
        float tx = fxc - W * 0.5f;
        float ty = fyc - playH * 0.5f;
        float worldW = game.numPiecesX * TILE, worldH = game.numPiecesY * TILE;
        if (worldW <= W) tx = (worldW - W) * 0.5f;
        else tx = std::max(0.0f, std::min(tx, worldW - W));
        if (worldH <= playH) ty = (worldH - playH) * 0.5f;
        else ty = std::max(0.0f, std::min(ty, worldH - playH));
        if (!camInit) {
            camX = tx;
            camY = ty;
            camInit = true;
        } else {
            // Follow faster when the player moves fast (fans), so the robot stays near the centre.
            float follow = game.player.fastSpeed_fixed > 1 ? 24.0f : 9.0f;
            float k = std::min(1.0f, dt * follow);
            camX += (tx - camX) * k;
            camY += (ty - camY) * k;
        }

        // Track the direction of travel. "Front" means the way the player is going (or the
        // last way it went when stopped). At the start there is no front: lines only.
        if (game.player.movX != 0 || game.player.movY != 0) {
            lastDirX = game.player.movX;
            lastDirY = game.player.movY;
        }

        // Mouse guide: a grid line to move along, a spin arrow in front of the player, or a
        // small spin arrow at a corner. The guide follows the drawn player.
        auto instrFromMouse = [&](float scx, float scy) -> MouseInstr {
            MouseInstr in;
            Vector2 mp = GetMousePosition();
            float dx = mp.x - scx, dy = mp.y - scy;
            float ax = std::fabs(dx), ay = std::fabs(dy);
            float big = std::max(ax, ay);
            if (big < 12.0f) return in; // cursor on the player: no instruction
            int mvx = 0, mvy = 0;
            if (ax >= ay) mvx = dx > 0 ? 1 : -1;
            else mvy = dy > 0 ? 1 : -1;
            if (lastDirX == 0 && lastDirY == 0) {
                // No travel direction yet: only lines, never a spin.
                in.kind = 1;
                in.dirX = mvx;
                in.dirY = mvy;
                return in;
            }
            // Forward and right components relative to the direction of travel (screen y down).
            float fwd = dx * lastDirX + dy * lastDirY;
            float rgt = -dx * lastDirY + dy * lastDirX;
            bool diagonal = std::fabs(ax - ay) <= 0.2f * big;
            if (diagonal) {
                // Front diagonal: one turn. Back diagonal: two turns. Right is clockwise.
                in.kind = 3;
                in.dirX = lastDirX; // heading: the arrow curls around the corner of the travel direction
                in.dirY = lastDirY;
                in.cornerX = dx > 0 ? 1 : -1;
                in.cornerY = dy > 0 ? 1 : -1;
                in.spinDir = rgt > 0.0f ? 1 : -1;
                in.spinTurns = fwd > 0.0f ? 1 : 2;
                return in;
            }
            if (mvx == lastDirX && mvy == lastDirY) {
                // Cursor directly in front of the travel direction: spin one turn.
                in.kind = 2;
                in.dirX = lastDirX;
                in.dirY = lastDirY;
                in.spinDir = rgt >= 0.0f ? 1 : -1;
                in.spinTurns = 1;
                return in;
            }
            in.kind = 1;
            in.dirX = mvx;
            in.dirY = mvy;
            return in;
        };

        // ---- Mouse handling: edit guide, motor guide, or move/spin guide.
        Vector2 mp = GetMousePosition();
        bool overUi = mouseOverUi(game, W, H, mp.x, mp.y);
        const Robot& P = game.player;
        float scx = fxc - camX, scy = fyc - camY;

        // HUD buttons (test mode and test shapes).
        bool uiClick = false;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && overUi) {
            for (const UiButton& b : uiButtons(game, W)) {
                if (mp.x >= b.rect.x && mp.y >= b.rect.y && mp.x <= b.rect.x + b.rect.width &&
                    mp.y <= b.rect.y + b.rect.height) {
                    pressUiButton(game, b.id);
                    uiClick = true;
                    break;
                }
            }
        }

        bool baseOk = !game.paused && P.alive && !P.dead && !anim.stair.owner && !game.pendingPlayerRestart;
        bool guideAllowed = baseOk && !P.isEditing;
        bool rightPressed = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        if (baseOk && !overUi && !clickLocked) {
            if (P.isEditing) {
                // Right click cycles the addee block type.
                if (rightPressed) {
                    int n = (int)P.invTypes.size();
                    if (n > 0) {
                        int cur = P.selectedType;
                        int next = (cur < 0 || cur >= n - 1) ? 0 : cur + 1;
                        game.inputSelectInventory(next);
                    }
                }
            } else if (rightPressed && guideAllowed) {
                game.inputEditToggle(); // right click enters edit mode
            }
        }

        auto robotCellAtMouse = [&](int& gx, int& gy) {
            gx = (int)std::floor((mp.x + camX) / TILE) - P.myX;
            gy = (int)std::floor((mp.y + camY) / TILE) - P.myY;
        };
        auto fillMouseGuide = [&](AnimState::MouseGuide& mg, const MouseInstr& in, bool locked) {
            mg.kind = in.kind;
            mg.dirX = in.dirX;
            mg.dirY = in.dirY;
            mg.spinDir = in.spinDir;
            mg.spinTurns = in.spinTurns;
            mg.cornerX = in.cornerX;
            mg.cornerY = in.cornerY;
            mg.locked = locked;
            mg.px = fxc;
            mg.py = fyc;
            mg.leftX = fxc + (P.minX - P.heartX - 0.5f) * TILE;
            mg.rightX = fxc + (P.maxX - P.heartX + 0.5f) * TILE;
            mg.topY = fyc + (P.minY - P.heartY - 0.5f) * TILE;
            mg.bottomY = fyc + (P.maxY - P.heartY + 0.5f) * TILE;
        };

        MouseInstr gi;
        anim.mouse = AnimState::MouseGuide();
        anim.edit = AnimState::EditGuide();
        anim.motor = AnimState::MotorGuide();

        if (clickLocked) {
            // Show the clicked highlight strongly until the next tick.
            gi = lockedInstr;
            if (gi.kind != 0) {
                AnimState::MouseGuide mg;
                fillMouseGuide(mg, gi, true);
                anim.mouse = mg;
            }
            if (lockedMotor.active) {
                AnimState::MotorGuide mgu;
                mgu.active = true;
                mgu.locked = true;
                mgu.motorX = lockedMotor.motorX;
                mgu.motorY = lockedMotor.motorY;
                mgu.cells = lockedMotor.cells;
                anim.motor = mgu;
            }
        } else if (P.isEditing) {
            if (baseOk && !overUi && !uiClick) {
                int gx = 0, gy = 0;
                robotCellAtMouse(gx, gy);
                bool insideBounds = gx >= P.minX - 1 && gx <= P.maxX + 1 && gy >= P.minY - 1 && gy <= P.maxY + 1;
                if (insideBounds) {
                    // Keep the keyboard cursor on the mouse cell for Enter / X.
                    game.player.editCurX = std::max(-1, std::min(gx, P.gridSize));
                    game.player.editCurY = std::max(-1, std::min(gy, P.gridSize));
                    AnimState::EditGuide eg;
                    eg.active = true;
                    eg.gx = gx;
                    eg.gy = gy;
                    bool inGrid = gx >= 0 && gy >= 0 && gx < P.gridSize && gy < P.gridSize;
                    if (inGrid && P.heart && gx == P.heartX && gy == P.heartY) {
                        eg.mode = 4; // exit edit mode
                    } else if (inGrid && P.grid[gx][gy]) {
                        eg.mode = game.connectedToHeart(game.player, gx, gy) ? 2 : 3; // remove, or impossible
                    } else {
                        int sel = P.selectedType;
                        bool hasType = sel >= 0 && sel < (int)P.invTypes.size();
                        if (hasType && game.isAddable(P, gx, gy)) {
                            eg.mode = 1; // add ghost
                            eg.type = P.invTypes[sel];
                            game.editPreviewPoint(P, gx, gy, eg.type, eg.pointX, eg.pointY);
                        } else {
                            eg.mode = 3; // impossible
                        }
                    }
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        if (eg.mode == 4) {
                            game.leaveEdit(game.player);
                        } else if (eg.mode == 2) {
                            game.deleteEditBlock(game.player, gx, gy);
                        } else if (eg.mode == 1) {
                            game.placeEditBlock(game.player, gx, gy);
                        }
                    } else {
                        anim.edit = eg;
                    }
                } else {
                    // Outside the edit bounds: highlight a move line (never a spin arrow).
                    float dx = mp.x - scx, dy = mp.y - scy;
                    int mvx = 0, mvy = 0;
                    if (std::fabs(dx) >= std::fabs(dy)) mvx = dx > 0 ? 1 : -1;
                    else mvy = dy > 0 ? 1 : -1;
                    gi.kind = 1;
                    gi.dirX = mvx;
                    gi.dirY = mvy;
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        // Strong highlight now; leave edit mode and move at the next tick.
                        pendingEditExit = true;
                        pendingEditMoveX = mvx;
                        pendingEditMoveY = mvy;
                        lockedInstr = gi;
                        clickLocked = true;
                    }
                    AnimState::MouseGuide mg;
                    fillMouseGuide(mg, gi, clickLocked);
                    anim.mouse = mg;
                }
            }
        } else if (guideAllowed && !overUi && !uiClick) {
            // Motor hover has priority over lines and spin arrows.
            int gx = 0, gy = 0;
            robotCellAtMouse(gx, gy);
            bool motorHit = false;
            if (gx >= 0 && gy >= 0 && gx < P.gridSize && gy < P.gridSize && P.grid[gx][gy] &&
                P.grid[gx][gy]->owner == &P) {
                for (Block* m : P.motors) {
                    if (!m || m->destroyed) continue;
                    if (m->type == "motor") {
                        std::vector<Block*> arm;
                        int dx = 0, dy = 0, steps = 0;
                        game.motorArm(game.player, m, arm, dx, dy, steps);
                        bool hit = (m->x == gx && m->y == gy);
                        for (Block* b : arm)
                            if (b && b->x == gx && b->y == gy) hit = true;
                        if (!hit) continue;
                        AnimState::MotorGuide mgu;
                        mgu.active = true;
                        mgu.motorX = m->x;
                        mgu.motorY = m->y;
                        mgu.cells.push_back({m->x, m->y});
                        for (Block* b : arm)
                            if (b && b != m) mgu.cells.push_back({b->x, b->y});
                        lockedMotor = LockedMotor();
                        lockedMotor.active = true;
                        lockedMotor.motorX = m->x;
                        lockedMotor.motorY = m->y;
                        lockedMotor.cells = mgu.cells;
                        motorHit = true;
                        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                            game.fireMotor(game.player, m);
                            lockedInstr = MouseInstr();
                            clickLocked = true;
                            mgu.locked = true;
                            anim.motor = mgu;
                        } else {
                            anim.motor = mgu;
                        }
                        break;
                    } else if (m->type == "spring" && m->x == gx && m->y == gy) {
                        AnimState::MotorGuide mgu;
                        mgu.active = true;
                        mgu.isSpring = true;
                        mgu.motorX = m->x;
                        mgu.motorY = m->y;
                        mgu.cells.push_back({m->x, m->y});
                        lockedMotor = LockedMotor();
                        lockedMotor.active = true;
                        lockedMotor.motorX = m->x;
                        lockedMotor.motorY = m->y;
                        lockedMotor.cells = mgu.cells;
                        motorHit = true;
                        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                            game.fireSpring(game.player, m);
                            lockedInstr = MouseInstr();
                            clickLocked = true;
                            mgu.locked = true;
                            anim.motor = mgu;
                        } else {
                            anim.motor = mgu;
                        }
                        break;
                    }
                }
            }
            if (!motorHit) {
                gi = instrFromMouse(scx, scy);
                if (gi.kind != 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    if (gi.kind == 1) game.inputMove(gi.dirX, gi.dirY);
                    else game.inputRotate(gi.spinDir * gi.spinTurns);
                    lockedInstr = gi;
                    clickLocked = true;
                    gi = lockedInstr;
                }
                if (gi.kind != 0) {
                    AnimState::MouseGuide mg;
                    fillMouseGuide(mg, gi, clickLocked);
                    anim.mouse = mg;
                }
            }
        }

        BeginDrawing();
        ClearBackground(Color{16, 19, 23, 255});
        renderer.draw(game, anim, camX, camY, W, H);
        EndDrawing();
    }

    renderer.unload();
    CloseWindow();
    return 0;
}
