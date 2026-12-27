// Face Robots - C++ terminal version.
// Usage: facerobots [--seed N] [--no-enemy] [--difficulty 0..1]
//                   [--script KEYS] [--auto N] [--selftest N] [--frame]
#include "game.hpp"
#include "render.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

using namespace fr;

static bool applyKey(Game& g, int key) {
    switch (key) {
        case 'w': case 'W': case KEY_UP: g.inputMove(0, -1); return true;
        case 's': case 'S': case KEY_DOWN: g.inputMove(0, 1); return true;
        case 'a': case 'A': case KEY_LEFT: g.inputMove(-1, 0); return true;
        case 'd': case 'D': case KEY_RIGHT: g.inputMove(1, 0); return true;
        case 'q': case 'Q': g.inputRotate(-1); return true;
        case 'e': case 'E': g.inputRotate(1); return true;
        case ' ': g.inputEditToggle(); return true;
        case KEY_ENTER: case '\n': g.inputConfirm(); return true;
        case 'x': case 'X': g.inputDelete(); return true;
        case '\t': g.inputNextMotor(); return true;
        case 'f': case 'F': g.inputFire(); return true;
        case 'p': case 'P': g.togglePause(); return true;
        case '?': case 'h': case 'H': g.showHelp = !g.showHelp; return true;
        case KEY_ESC: g.showHelp = false; return true;
        case KEY_CTRL_C: return false;
        default:
            if (key >= '1' && key <= '9') { g.inputSelectInventory(key - '1'); return true; }
            if (key == '0') { g.inputSelectInventory(9); return true; }
            return true;
    }
}

// Simple player bot used only by --auto to exercise the game logic.
static void autoPlay(Game& g) {
    Robot& P = g.player;
    if (!P.alive || P.dead) return;
    if (P.isEditing) {
        // Exercise edit mode: move the cursor, try to place / delete, then leave.
        static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int k = (int)(g.ticks / 3) % 4;
        if (g.ticks % 3 == 0) {
            if (!P.invTypes.empty()) g.inputSelectInventory((int)((g.ticks / 40) % P.invTypes.size()));
            g.inputMove(dd[k][0], dd[k][1]);
        } else if (g.ticks % 3 == 1) {
            if (g.ticks % 6 == 1) g.inputConfirm();
            else g.inputDelete();
        } else if (g.ticks % 30 == 0) {
            g.inputEditToggle();
        }
        if (g.ticks % 45 == 44) g.inputEditToggle();
        return;
    }
    if (g.ticks % 97 == 0) {
        g.inputEditToggle();
        return;
    }
    if (g.ticks % 5 == 4 && !P.motors.empty()) g.inputFire();

    int tx, ty;
    int hx = P.myX + P.heartX, hy = P.myY + P.heartY;
    if (g.enemyExists && g.enemy.alive && !g.enemy.dead) {
        if (P.blindTimer == 0 && g.ticks % 11 < 9) {
            tx = (g.enemy.myX + g.enemy.heartX) - hx;
            ty = (g.enemy.myY + g.enemy.heartY) - hy;
        } else {
            tx = (int)(g.fxRng.seededRandom(-5, 5));
            ty = (int)(g.fxRng.seededRandom(-5, 5));
        }
    } else if (g.land) {
        tx = g.land->objX - hx;
        ty = g.land->objY - hy;
    } else {
        return;
    }
    int dx = 0, dy = 0;
    if (std::abs(tx) >= std::abs(ty)) {
        dx = tx > 0 ? 1 : (tx < 0 ? -1 : 0);
        if (dx == 0) dy = ty >= 0 ? 1 : -1;
    } else {
        dy = ty > 0 ? 1 : (ty < 0 ? -1 : 0);
        if (dy == 0) dx = tx >= 0 ? 1 : -1;
    }
    if ((P.blocked || P.blockedByLandscape) && g.ticks % 9 != 0) {
        int px = -dy, py = dx;
        if (g.ticks % 2 == 0) { px = -px; py = -py; }
        dx = px;
        dy = py;
    }
    if (!g.hasKnifeDir(P, dx, dy)) {
        int rot = g.bestKnifeRotation(P, dx, dy);
        if (rot != 0 && (int)(g.ticks % 8) < 4) {
            g.inputRotate(rot);
            return;
        }
    }
    g.inputMove(dx, dy);
    if (P.stairsHere && g.ticks % 3 == 0) g.inputConfirm();
}

static int selfTest(int count) {
    int failures = 0;
    Rng r;
    r.seed = 12345;
    for (int i = 0; i < count; i++) {
        long long seed = 1000000 + (long long)r.seededRandom(0, 900000);
        double gs = r.seededRandomDouble(0, 1);
        bool initial = (i % 5 == 0);
        long long startSeed = initial ? seed : -1;
        double startGs = initial ? gs : -2.0;
        Landscape L = buildLandscape(seed, gs, startSeed, startGs, false, 0, 0.0, {}, 0);
        int w = L.width(), h = L.height();
        bool bad = false;
        std::string why;
        if (w < 5 || h < 5 || w > 200 || h > 200) { bad = true; why += "size "; }
        int floors = 0;
        for (int x = 0; x < w; x++)
            for (int y = 0; y < h; y++) {
                if (L.map[x][y] == 1) floors++;
                if (L.map[x][y] != 0 && L.map[x][y] != 1) { bad = true; why += "cell "; }
            }
        if (floors < 20) { bad = true; why += "floors "; }
        if (L.enemyXs.size() != L.enemyYs.size()) { bad = true; why += "enemyXY "; }
        if (L.enemyXs.empty()) { bad = true; why += "noEnemySpawn "; }
        for (size_t e = 0; e < L.enemyXs.size(); e++)
            if (L.enemyXs[e] < 0 || L.enemyXs[e] >= w || L.enemyYs[e] < 0 || L.enemyYs[e] >= h) {
                bad = true;
                why += "enemyOOB ";
            }
        for (const Stair& s : L.stairs)
            if (s.x < 0 || s.y < 0 || s.x + 1 >= w || s.y + 1 >= h) { bad = true; why += "stairOOB "; }
        if (initial && L.stairs.empty()) { bad = true; why += "noInitialStairs "; }
        if (L.objX < 0 || L.objY < 0 || L.objX >= w || L.objY >= h) { bad = true; why += "objOOB "; }
        if (initial) {
            if (L.playerX < 0 || L.playerY < 0 || L.playerX >= w || L.playerY >= h) {
                bad = true;
                why += "playerOOB ";
            } else if (L.map[L.playerX][L.playerY] != 1) {
                bad = true;
                why += "playerNotFloor ";
            }
        }
        if (L.enemyGrid.empty() || L.enemyGrid.size() != L.enemyGrid[0].size()) {
            bad = true;
            why += "enemyGrid ";
        }
        if (bad) {
            failures++;
            std::cerr << "landscape " << i << " seed " << seed << " FAILED [" << why << "] (" << w
                      << "x" << h << ", stairs " << L.stairs.size() << ", enemies " << L.enemyXs.size()
                      << ")\n";
        }
    }
    std::cout << "selftest: " << count << " landscapes, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

static void printHelp() {
    std::cout
        << "Face Robots (C++ terminal version)\n\n"
        << "Options:\n"
        << "  --seed N          Start in world N (default: from the clock)\n"
        << "  --no-enemy        Do not spawn enemies\n"
        << "  --difficulty D    Enemy difficulty 0..1 (default 0)\n"
        << "  --script KEYS     Run a script of keys (one tick after each key), then exit\n"
        << "  --auto N          Let a simple bot play N ticks, then print a summary and exit\n"
        << "  --selftest N      Generate N landscapes and validate them\n"
        << "  --frame           With --script/--auto: print the final frame\n"
        << "  --help            Show this help\n\n"
        << "Controls:\n"
        << "  WASD or arrow keys  move (in edit mode: move the cursor)\n"
        << "  Q / E               turn the robot anticlockwise / clockwise\n"
        << "  Space               stop and toggle edit mode\n"
        << "  Enter               take the stairs / place a block in edit mode\n"
        << "  X                   delete the block under the cursor (edit mode)\n"
        << "  1-9, 0              select an inventory block (edit mode)\n"
        << "  Tab                 select next motor or spring\n"
        << "  F                   fire the selected motor or spring\n"
        << "  P                   pause\n"
        << "  ?  or  H            show or hide the help panel\n"
        << "  Esc                 close the help panel\n"
        << "  Ctrl+C              quit\n";
}

static void printSummary(const Game& g) {
    std::cout << "seed=" << g.origSeed << " arena=" << g.curSeed << " ticks=" << g.ticks
              << " time=" << g.gameTime << "\n";
    std::cout << "player pos=(" << g.player.myX << "," << g.player.myY << ") blocks="
              << g.player.totalNumBlocks << " facing=" << g.player.facing << " speed="
              << g.player.fastSpeed_fixed << " editing=" << (g.player.isEditing ? 1 : 0)
              << " inv=" << g.player.invTypes.size() << " dead=" << (g.player.dead ? 1 : 0)
              << "\n";
    std::cout << "thief=" << (g.enemyExists && g.enemy.isThief ? 1 : 0) << " ";
    std::cout << "enemy exists=" << (g.enemyExists ? 1 : 0) << " blocks=" << g.enemy.totalNumBlocks
              << " pos=(" << g.enemy.myX << "," << g.enemy.myY << ")"
              << " dead=" << (g.enemy.dead ? 1 : 0) << "\n";
    int obstacles = 0, collectables = 0;
    for (auto& col : g.gameGrid)
        for (Block* b : col) {
            if (!b) continue;
            if (b->type == "obstacle") obstacles++;
            if (b->collectable) collectables++;
        }
    std::cout << "arena size=" << g.numPiecesX << "x" << g.numPiecesY << " obstacles=" << obstacles
              << " collectables=" << collectables << "\n";
    std::cout << "objective=" << g.currentObjective << " done=" << (g.objectiveDone ? 1 : 0)
              << " marker=" << (g.objMarkerActive ? 1 : 0) << " message=\"" << g.message << "\"\n";
}

int main(int argc, char** argv) {
    GameOptions opt;
    std::string script;
    bool runScript = false;
    bool showFrame = false;
    int autoTicks = 0;
    int selfTestCount = 0;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            printHelp();
            return 0;
        } else if (a == "--selftest" && i + 1 < argc) {
            selfTestCount = std::atoi(argv[++i]);
        } else if (a == "--auto" && i + 1 < argc) {
            autoTicks = std::atoi(argv[++i]);
        } else if (a == "--seed" && i + 1 < argc) {
            opt.worldSeed = std::atoll(argv[++i]);
        } else if (a == "--no-enemy") {
            opt.noEnemy = true;
        } else if (a == "--difficulty" && i + 1 < argc) {
            opt.difficulty = std::atof(argv[++i]);
        } else if (a == "--script" && i + 1 < argc) {
            script = argv[++i];
            runScript = true;
        } else if (a == "--frame") {
            showFrame = true;
        } else {
            std::cerr << "Unknown option: " << a << "\n";
            printHelp();
            return 2;
        }
    }

    if (selfTestCount > 0) return selfTest(selfTestCount);

    Game game;
    game.newGame(opt);

    if (autoTicks > 0) {
        for (int t = 0; t < autoTicks; t++) {
            autoPlay(game);
            game.tick();
        }
        printSummary(game);
        if (showFrame) std::cout << renderFrame(game, 100, 34);
        return 0;
    }

    if (runScript) {
        size_t i = 0;
        while (i < script.size()) {
            char c = script[i++];
            if (c == ':') { // ':' = skip 10 ticks
                for (int t = 0; t < 10; t++) game.tick();
                continue;
            }
            if (c == '|') { // '|' = one tick without a key
                game.tick();
                continue;
            }
            if (!applyKey(game, (unsigned char)c)) break;
            game.tick();
        }
        printSummary(game);
        if (showFrame) std::cout << renderFrame(game, 100, 34);
        return 0;
    }

    Terminal term;
    if (!term.init()) {
        std::cerr << "Could not set up the terminal.\n";
        return 1;
    }

    auto last = std::chrono::steady_clock::now();
    double acc = 0.0;
    bool dirty = true;
    bool running = true;
    const int stepMs = 20;

    while (running) {
        int key = term.readKey(stepMs);
        if (key == KEY_EOF) break; // input closed: exit
        bool sawKey = false;
        while (key != KEY_TIMEOUT && key != KEY_EOF) {
            if (!applyKey(game, key)) {
                running = false;
                break;
            }
            sawKey = true;
            key = term.readKey(0);
        }
        if (!running) break;

        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        if (dt > 0.5) dt = 0.5; // don't catch up after a long stall
        acc += dt;
        while (acc >= game.tickSeconds) {
            acc -= game.tickSeconds;
            game.tick();
            dirty = true;
        }
        if (sawKey) dirty = true;
        if (dirty) {
            int cols, rows;
            term.getSize(cols, rows);
            std::string frame = renderFrame(game, cols, rows);
            ssize_t ignored = write(STDOUT_FILENO, frame.data(), frame.size());
            (void)ignored;
            dirty = false;
        }
    }
    term.shutdown();
    return 0;
}
