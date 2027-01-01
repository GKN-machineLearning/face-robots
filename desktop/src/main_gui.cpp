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
        "  --no-enemy        Do not spawn enemies\n"
        "  --difficulty D    Enemy difficulty 0..1 (default 0)\n"
        "  --headless N      Run N game ticks without a window, print a status line and exit\n"
        "  --help            Show this help\n\n"
        "Controls:\n"
        "  WASD or arrow keys  move (in edit mode: move the cursor)\n"
        "  Q / E               turn the robot anticlockwise / clockwise\n"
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

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        // Keys do nothing while the player goes down the stairs.
        int key = 0;
        while ((key = GetKeyPressed()) != 0)
            if (!anim.stair.owner) applyKey(game, key);
        // A held move or turn key repeats at the OS key-repeat rate.
        static const int repeatKeys[] = {KEY_W, KEY_A, KEY_S, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
                                         KEY_Q, KEY_E};
        if (!anim.stair.owner)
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
                game.tick();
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
        if (game.player.isEditing) {
            float inv = 1.0f - anim.alpha;
            float px = game.player.myX + anim.playerFromDx * inv; // drawn player position, in cells
            float py = game.player.myY + anim.playerFromDy * inv;
            fxc = (px + game.player.editCurX + 0.5f) * TILE;
            fyc = (py + game.player.editCurY + 0.5f) * TILE;
        } else {
            drawnHeartCenter(game, anim, game.player, fxc, fyc);
        }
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

        BeginDrawing();
        ClearBackground(Color{18, 28, 14, 255});
        renderer.draw(game, anim, camX, camY, W, H);
        EndDrawing();
    }

    renderer.unload();
    CloseWindow();
    return 0;
}
