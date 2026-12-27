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
        "  P                   pause\n"
        "  H  or  F1           show or hide the help panel\n"
        "  Esc                 close the help panel\n"
        "  F11                 toggle fullscreen\n"
        "  Close the window    quit\n");
}

// Find the repo's images/ folder next to the program or one/two levels up.
static std::string findImagesDir() {
    std::string app = GetApplicationDirectory(); // ends with a path separator
    std::string cands[] = {app + "images/", app + "../images/", app + "../../images/",
                           "images/",      "../images/",      "../../images/"};
    for (const std::string& c : cands) {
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

    std::string dir = findImagesDir();
    GuiRenderer renderer;
    if (dir.empty() || !renderer.load(dir)) {
        TraceLog(LOG_ERROR, "Face Robots: cannot load images/ (it must be next to the program or one level up)");
        std::fprintf(stderr, "Face Robots: cannot load images/. Run the game from its build folder or the repo root.\n");
        CloseWindow();
        return 1;
    }

    float camX = 0.0f, camY = 0.0f;
    bool camInit = false;
    double acc = 0.0;
    double last = GetTime();

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F11)) ToggleFullscreen();

        int key = 0;
        while ((key = GetKeyPressed()) != 0) applyKey(game, key);
        // A held move or turn key repeats at the OS key-repeat rate.
        static const int repeatKeys[] = {KEY_W, KEY_A, KEY_S, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
                                         KEY_Q, KEY_E};
        for (int k : repeatKeys)
            if (IsKeyPressedRepeat(k)) applyKey(game, k);

        double now = GetTime();
        float dt = (float)(now - last);
        last = now;
        if (dt > 0.25f) dt = 0.25f;

        if (!game.paused) {
            acc += dt;
            int guard = 0;
            while (acc >= game.tickSeconds && guard++ < 8) {
                acc -= game.tickSeconds;
                game.tick();
            }
        } else {
            acc = 0.0;
        }

        // Camera: follow the player's heart (or the edit cursor), keep the view inside the arena.
        int W = GetScreenWidth(), H = GetScreenHeight();
        float playH = (float)H - 140.0f; // the HUD panel covers the bottom of the screen
        if (playH < 200.0f) playH = (float)H * 0.6f;
        int fx = game.player.isEditing ? game.player.myX + game.player.editCurX
                                       : game.player.myX + game.player.heartX;
        int fy = game.player.isEditing ? game.player.myY + game.player.editCurY
                                       : game.player.myY + game.player.heartY;
        float tx = (fx + 0.5f) * TILE - W * 0.5f;
        float ty = (fy + 0.5f) * TILE - playH * 0.5f;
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
            float k = std::min(1.0f, dt * 9.0f);
            camX += (tx - camX) * k;
            camY += (ty - camY) * k;
        }

        BeginDrawing();
        ClearBackground(Color{18, 28, 14, 255});
        renderer.draw(game, camX, camY, W, H);
        EndDrawing();
    }

    renderer.unload();
    CloseWindow();
    return 0;
}
