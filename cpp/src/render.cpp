#include "render.hpp"
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace fr {

static const char* RST = "\x1b[0m";

static std::string colorCode(const std::string& name) {
    if (name == "green") return "92";
    if (name == "red") return "91";
    if (name == "gold") return "1;33";
    if (name == "yellow") return "93";
    if (name == "cyan") return "96";
    if (name == "blue") return "94";
    if (name == "magenta" || name == "purple") return "95";
    if (name == "black") return "30";
    if (name == "white") return "37";
    return "92";
}

static std::string arrowGlyph(int px, int py) {
    if (px == 1) return ">";
    if (px == -1) return "<";
    if (py == 1) return "v";
    if (py == -1) return "^";
    return "*";
}

static std::string blockGlyph(const Block* b) {
    if (!b) return " ";
    const std::string& t = b->type;
    if (t == "wall") return "\xe2\x96\x88"; // full block
    if (t == "heart") return "\xe2\x99\xa5"; // heart suit
    if (t == "knife") return arrowGlyph(b->pointX, b->pointY);
    if (t == "motor") return "M";
    if (t == "spring") return "S";
    if (t == "fan") return "F";
    if (t == "ladder") return "H";
    if (t == "crystal") return "\xe2\x99\xa6"; // diamond
    if (t == "blinder") return "B";
    if (t == "scrambler") return "?";
    if (t == "chain") return "C";
    if (t == "obstacle") return "#";
    return "*";
}

// Returns exactly 2 display columns for the cell, with ANSI colour codes.
static std::string cellText(const Game& g, int x, int y) {
    const Robot& P = g.player;
    bool inArena = g.inArena(x, y);
    bool editing = P.isEditing;
    int curX = P.myX + P.editCurX, curY = P.myY + P.editCurY;
    bool isCursor = editing && x == curX && y == curY;

    auto wrap = [&](const std::string& sgr, const std::string& glyph) -> std::string {
        std::string out = "\x1b[" + sgr + "m" + glyph + " ";
        if (isCursor) out = "\x1b[7m" + out + "\x1b[27m";
        return out + RST;
    };

    if (!inArena) {
        if (isCursor) return "\x1b[7m  \x1b[27m" + std::string(RST);
        return "  ";
    }

    // Stairs (2x2 area). Highlight when the player stands on them.
    for (const Stair& s : g.land->stairs) {
        if (x >= s.x && x <= s.x + 1 && y >= s.y && y <= s.y + 1) {
            bool active = (&s == P.stairsHere);
            if (active) return wrap("1;30;43", "\xe2\x89\xa1"); // black on yellow
            return wrap("1;94", "\xe2\x89\xa1");
        }
    }

    // Ladders are drawn on top: after a climb a ladder rests on the wall cell.
    for (int ri = 0; ri < 2; ri++) {
        const Robot& LR = ri == 0 ? g.player : g.enemy;
        if (ri == 1 && !(g.enemyExists && g.enemy.alive && !g.enemy.dead)) continue;
        if (LR.gridSize <= 0) continue;
        for (int gx = 0; gx < LR.gridSize; gx++)
            for (int gy = 0; gy < LR.gridSize; gy++) {
                Block* lb = LR.grid[gx][gy];
                if (!lb || lb->type != "ladder") continue;
                if (LR.myX + gx == x && LR.myY + gy == y) {
                    if (ri == 0) return wrap("1;95", "H");
                    return wrap("1;93", "H");
                }
            }
    }

    Block* b = g.gameGrid[x][y];
    if (!b) {
        if (g.objMarkerActive && !g.objectiveDone && g.land && x == g.land->objX &&
            y == g.land->objY)
            return wrap("1;33", "\xe2\x98\x85"); // star
        return wrap("90", "\xc2\xb7");          // middle dot
    }

    bool playerBlock = (b->owner == &P);
    bool enemyBlock = (b->owner != nullptr && b->owner->isEnemy);

    // Blinded: hide everything except your own blocks.
    if (P.blindTimer > 0 && !playerBlock && !b->collectable) {
        return wrap("90", "\xe2\x96\x91");
    }

    if (b->collectable) {
        std::string glyph = blockGlyph(b);
        if (b->type == "wall") glyph = "\xe2\x96\x91";
        return wrap("1;4;33", glyph); // bold underlined gold
    }

    if (playerBlock) {
        if (b->type == "heart") return wrap("1;97;44", "\xe2\x99\xa5");
        if (b->type == "wall") return wrap("96", "\xe2\x96\x88");
        if (b->type == "knife") return wrap("1;96", blockGlyph(b));
        if (b->type == "obstacle") return wrap("97", "#");
        return wrap("1;96", blockGlyph(b));
    }
    if (enemyBlock) {
        bool thief = b->owner && b->owner->isThief;
        std::string col = thief ? "1;93" : "1;91";
        if (b->type == "heart") return wrap(thief ? "1;30;43" : "1;97;41", "\xe2\x99\xa5");
        if (b->type == "wall") return wrap(col, "\xe2\x96\x88");
        return wrap(col, blockGlyph(b));
    }

    // Landscape obstacle.
    double ratio = b->origStrength > 0 ? (double)b->resistance / (double)b->origStrength : 0.0;
    if (ratio > 0.66) return wrap("97", "\xe2\x96\x93"); // light shade
    if (ratio > 0.33) return wrap("37", "\xe2\x96\x92"); // medium shade
    return wrap("90", "\xe2\x96\x91");                   // dark shade
}

static int utf8Len(unsigned char c) {
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

// Display width of a string in columns (ANSI colour codes count as 0).
static int visWidth(const std::string& s) {
    int w = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0x1b) {
            i++;
            if (i < s.size() && s[i] == '[') {
                i++;
                while (i < s.size() && !(s[i] >= '@' && s[i] <= '~')) i++;
                if (i < s.size()) i++;
            }
            continue;
        }
        i += utf8Len(c);
        w++;
    }
    return w;
}

// Cut a styled string to at most "width" columns and add "..." when it is too long.
static std::string fitLine(const std::string& s, int width) {
    if (width <= 0) return "";
    if (visWidth(s) <= width) return s;
    std::string out;
    int w = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0x1b) {
            size_t j = i + 1;
            if (j < s.size() && s[j] == '[') {
                j++;
                while (j < s.size() && !(s[j] >= '@' && s[j] <= '~')) j++;
                if (j < s.size()) j++;
            }
            out.append(s, i, j - i);
            i = j;
            continue;
        }
        int len = utf8Len(c);
        if (w + 1 > width - 1) break;
        out.append(s, i, len);
        i += len;
        w++;
    }
    out += "\xe2\x80\xa6";
    out += RST;
    return out;
}

static std::string padRight(const std::string& s, int width) {
    int len = visWidth(s);
    if (len >= width) return s;
    return s + std::string(width - len, ' ');
}

static std::string fmtTime(double t) {
    std::ostringstream os;
    os.setf(std::ios::fixed);
    os.precision(1);
    os << t << "s";
    return os.str();
}

static std::string fitBest(const std::string& full, const std::string& shortText, int cols,
                           const std::string& sgr) {
    if (visWidth(full) <= cols) return "\x1b[" + sgr + "m" + full + RST;
    if (!shortText.empty() && visWidth(shortText) <= cols)
        return "\x1b[" + sgr + "m" + shortText + RST;
    std::string pick = shortText.empty() ? full : shortText;
    return fitLine("\x1b[" + sgr + "m" + pick + RST, cols);
}

std::string renderFrame(const Game& g, int cols, int rows) {
    std::ostringstream out;
    if (cols < 44 || rows < 14) {
        out << "\x1b[H\x1b[2J";
        out << "Face Robots - terminal too small (" << cols << "x" << rows
            << "). Need at least 44x14.\r\n";
        return out.str();
    }

    int viewW = std::max(10, cols / 2 - 1);
    int viewH = std::max(6, rows - 6);
    int PX = g.numPiecesX, PY = g.numPiecesY;

    int heartAbsX = g.player.isEditing ? g.player.myX + g.player.editCurX
                                       : g.player.myX + g.player.heartX;
    int heartAbsY = g.player.isEditing ? g.player.myY + g.player.editCurY
                                       : g.player.myY + g.player.heartY;
    int camX = heartAbsX - viewW / 2;
    int camY = heartAbsY - viewH / 2;
    camX = std::max(0, std::min(camX, std::max(0, PX - viewW)));
    camY = std::max(0, std::min(camY, std::max(0, PY - viewH)));

    out << "\x1b[?25l\x1b[H";

    // ---- top line: message (full message first; the arena label and time give way)
    std::string msg = g.message.empty() ? g.defaultMessage() : g.message;
    std::string leftSty = g.paused
                              ? "\x1b[1;93mPAUSED - press P to continue" + std::string(RST)
                              : "\x1b[" + colorCode(g.messageColor) + "m" + msg + RST;
    std::string label = "Arena " + std::to_string(g.curSeed) + "  " + fmtTime(g.gameTime);
    std::string timeOnly = fmtTime(g.gameTime);
    std::string right1;
    if (visWidth(msg) + 3 + visWidth(label) <= cols) right1 = label;
    else if (visWidth(msg) + 3 + visWidth(timeOnly) <= cols) right1 = timeOnly;
    int rw = visWidth(right1);
    if (rw == 0) {
        out << fitLine(leftSty, cols) << "\x1b[K";
    } else {
        out << padRight(fitLine(leftSty, cols - rw - 2), cols - rw - 1) << "\x1b[37m" << right1 << RST
            << "\x1b[K";
    }
    out << "\r\n";

    // ---- second line: objective + speed and enemy status
    std::string objPlain = "OBJECTIVE: " + g.objectiveText(g.currentObjective);
    if (g.objectiveDone)
        objPlain += "  [DONE " + fmtTime(g.objectiveDoneTime) + "]";
    else if (g.currentObjective == "killEnemy")
        objPlain += "  [" + std::to_string((int)g.enemy.totalNumBlocks) + " blocks left]";
    else
        objPlain += "  [" + fmtTime(g.gameTime - g.objectiveStart) + " - touch the star]";

    std::string enemyFull, enemyShort;
    if (g.noEnemyMode) {
        enemyFull = "off";
        enemyShort = "off";
    } else if (g.enemyExists && g.enemy.alive && !g.enemy.dead) {
        if (g.enemy.isThief) {
            enemyFull = "THIEF " + std::to_string(g.enemy.totalNumBlocks) + " blk";
            enemyShort = "T" + std::to_string(g.enemy.totalNumBlocks) + "b";
        } else {
            enemyFull = std::to_string(g.enemy.totalNumBlocks) + " blk";
            enemyShort = std::to_string(g.enemy.totalNumBlocks) + "b";
        }
    } else {
        enemyFull = "respawning";
        enemyShort = "...";
    }
    std::string spd = std::to_string(g.player.fastSpeed_fixed);
    std::string statusFull = "Speed x" + spd + " | Enemy: " + enemyFull;
    std::string statusShort = "x" + spd + " | " + enemyShort;
    if (g.player.blindTimer > 0) {
        std::string b = std::to_string(g.player.blindTimer / 6) + "s";
        statusFull += " | BLIND " + b;
        statusShort += " | B" + b;
    }
    if (g.player.scrambleTimer > 0) {
        std::string sc = std::to_string(g.player.scrambleTimer / 6) + "s";
        statusFull += " | SCRAMBLED " + sc;
        statusShort += " | S" + sc;
    }
    std::string objSty = "\x1b[1;93m" + objPlain + RST;
    std::string line2;
    if (visWidth(objPlain) + visWidth(statusFull) + 2 <= cols)
        line2 = padRight(objSty, cols - visWidth(statusFull) - 1) + "\x1b[37m" + statusFull + RST;
    else if (visWidth(objPlain) + visWidth(statusShort) + 2 <= cols)
        line2 = padRight(objSty, cols - visWidth(statusShort) - 1) + "\x1b[97m" + statusShort + RST;
    else
        line2 = fitLine(objSty, cols);
    out << line2 << "\x1b[K\r\n";

    // ---- map (or help panel)
    if (g.showHelp) {
        static const char* helpLines[] = {
            "HELP  -  press ? or Esc to close",
            "",
            "  WASD / arrows   move the robot (edit mode: cursor)",
            "  Q / E           turn the robot left / right",
            "  Space           stop and toggle edit mode",
            "  Enter           take the stairs",
            "  Enter           place the selected block (edit mode)",
            "  X               delete the block under the cursor",
            "  1-9, 0          choose an inventory block",
            "  Tab             choose the next motor or spring",
            "  F               fire the chosen motor or spring",
            "  P               pause",
            "  ?  or  H        show or hide this help",
            "  Esc             close this help",
            "  Ctrl+C          quit",
            "",
            "Goal: destroy the enemy heart, or touch the star.",
            "A ladder (H) lets you cross a wall: stand next to",
            "stone with a ladder pointing at it, then move into",
            "the wall. Blue squares are stairs: stand on them",
            "and press Enter.",
        };
        int n = (int)(sizeof(helpLines) / sizeof(helpLines[0]));
        for (int sy = 0; sy < viewH; sy++) {
            std::string line = sy < n ? std::string(" ") + helpLines[sy] : std::string();
            if (sy == 0) out << "\x1b[1;96m" << fitLine(line, cols - 1) << RST;
            else out << "\x1b[37m" << fitLine(line, cols - 1) << RST;
            out << "\x1b[K";
            if (sy != viewH - 1) out << "\r\n";
        }
        out << "\r\n";
    } else {
        for (int sy = 0; sy < viewH; sy++) {
            int wy = camY + sy;
            std::string line;
            line.reserve(viewW * 24);
            for (int sx = 0; sx < viewW; sx++) {
                int wx = camX + sx;
                if (wx >= PX || wy >= PY) {
                    line += "  ";
                    continue;
                }
                line += cellText(g, wx, wy);
            }
            out << line << "\x1b[K";
            if (sy != viewH - 1) out << "\r\n";
        }
        out << "\r\n";
    }

    // ---- inventory (wraps onto a second line when it does not fit)
    out << "\x1b[K";
    if (g.player.invTypes.empty()) {
        out << "\x1b[90mBLOCKS: (none collected yet)" + std::string(RST);
        out << "\r\n\x1b[K";
    } else {
        std::string line;
        int used = 8;
        line = "\x1b[37mBLOCKS:" + std::string(RST) + " ";
        auto flush = [&](bool last) {
            out << fitLine(line, cols);
            out << "\r\n\x1b[K";
            line = "        ";
            used = 8;
            (void)last;
        };
        for (size_t i = 0; i < g.player.invTypes.size(); i++) {
            std::string item = "[" + std::to_string(i + 1) + "]" + g.player.invTypes[i] + "\xc3\x97" +
                               std::to_string(g.player.invQuants[i]);
            bool sel = g.player.isEditing && (int)i == g.player.selectedType;
            std::string styled = sel ? "\x1b[1;7;33m" + item + RST : item;
            int w = visWidth(item);
            if (used + w > cols && used > 8) flush(false);
            line += styled + " ";
            used += w + 1;
        }
        out << fitLine(line, cols);
        out << "\r\n\x1b[K";
    }

    // ---- controls line
    std::string ctlFull = g.player.isEditing
                              ? "EDIT MODE: WASD/arrows move cursor | Enter add block | X delete | 1-9 pick block | Space finish"
                              : "WASD/arrows move | Q/E turn | Space stop+edit | F fire | Tab switch motor/spring | Enter stairs | P pause | ? help | Ctrl+C quit";
    std::string ctlShort = g.player.isEditing
                               ? "WASD cursor | Enter add | X del | 1-9 pick | Space done"
                               : "WASD move | Q/E turn | Space edit | F fire | ? help";
    out << fitBest(ctlFull, ctlShort, cols, g.player.isEditing ? "1;93" : "90") << "\x1b[K\r\n\x1b[K";

    // ---- motors / edit status line
    std::string stFull, stShort;
    if (g.player.isEditing) {
        int gx = g.player.editCurX, gy = g.player.editCurY;
        int ax = g.player.myX + gx, ay = g.player.myY + gy;
        std::string where = "robot (" + std::to_string(gx) + "," + std::to_string(gy) + ") arena (" +
                            std::to_string(ax) + "," + std::to_string(ay) + ")";
        stFull = "EDIT MODE | cursor " + where;
        stShort = "EDIT | " + where;
        if (g.player.selectedType >= 0 && g.player.selectedType < (int)g.player.invTypes.size()) {
            std::string type = g.player.invTypes[g.player.selectedType];
            bool can = g.isAddable(g.player, gx, gy);
            stFull += " | selected: " + type + (can ? " | can place here" : " | cannot place here");
            stShort += " | " + type + (can ? " | can place" : " | cannot place");
        } else {
            stFull += " | no block selected";
            stShort += " | no block selected";
        }
    } else if (!g.player.motors.empty()) {
        Block* m = g.player.motors[std::max(0, std::min((int)g.player.motors.size() - 1,
                                                        g.player.selectedMotorInd))];
        std::string num = std::to_string(g.player.selectedMotorInd + 1) + "/" + std::to_string(g.player.motors.size());
        stFull = "Motor/spring " + num + " selected: " + m->type;
        stShort = "Motor " + num + ": " + m->type;
        if (m->type == "spring") {
            stFull += " x" + std::to_string(m->quantity) + (m->weapon ? " (has weapon)" : " (NO weapon)");
            stShort += " x" + std::to_string(m->quantity) + (m->weapon ? " (weapon)" : " (NO weapon)");
        }
        stFull += " | Tab to switch, F to fire";
        stShort += " | Tab switch, F fire";
    } else {
        stFull = "No motor or spring on the robot. Add one in edit mode (Space).";
        stShort = "No motor or spring yet. Add one in edit mode.";
    }
    out << fitBest(stFull, stShort, cols, "90");
    out << "\x1b[J";
    return out.str();
}

// ---------------------------------------------------------------------------
// Terminal handling
// ---------------------------------------------------------------------------

static termios g_origTermios;
static bool g_terminalActive = false;

static void restoreTerminal() {
    if (g_terminalActive) {
        g_terminalActive = false;
        tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
        const char esc[] = "\x1b[?25h\x1b[?1049l";
        ssize_t ignored = write(STDOUT_FILENO, esc, sizeof(esc) - 1);
        (void)ignored;
    }
}

bool Terminal::init() {
    if (isatty(STDIN_FILENO)) {
        if (tcgetattr(STDIN_FILENO, &g_origTermios) != 0) return false;
        termios rawMode = g_origTermios;
        rawMode.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
        rawMode.c_iflag &= ~(IXON | ICRNL | INLCR | BRKINT | ISTRIP);
        rawMode.c_cc[VMIN] = 0;
        rawMode.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &rawMode) != 0) return false;
        raw = true;
        g_terminalActive = true;
        std::atexit(restoreTerminal);
    } else {
        raw = false;
    }
    const char enter[] = "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H";
    ssize_t ignored = write(STDOUT_FILENO, enter, sizeof(enter) - 1);
    (void)ignored;
    altScreen = true;
    return true;
}

void Terminal::shutdown() {
    restoreTerminal();
    raw = false;
    altScreen = false;
}

void Terminal::getSize(int& cols, int& rows) const {
    cols = 80;
    rows = 24;
    winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        cols = ws.ws_col;
        rows = ws.ws_row;
    }
}

int Terminal::readKey(int timeoutMs) {
    auto fill = [&](int ms) -> int {
        pollfd pfd;
        pfd.fd = STDIN_FILENO;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int r = poll(&pfd, 1, ms);
        if (r <= 0) return 0;
        unsigned char tmp[64];
        ssize_t n = read(STDIN_FILENO, tmp, sizeof(tmp));
        if (n == 0) return -1;
        if (n < 0) return 0;
        for (ssize_t i = 0; i < n; i++) buf.push_back(tmp[i]);
        return 1;
    };
    auto pop = [&]() -> int {
        if (buf.empty()) return -1;
        int c = buf.front();
        buf.erase(buf.begin());
        return c;
    };

    if (buf.empty()) {
        int r = fill(timeoutMs);
        if (r < 0) return KEY_EOF;
        if (r == 0) return KEY_TIMEOUT;
    }
    int c = pop();
    if (c == 27) {
        if (buf.empty()) fill(25);
        if (!buf.empty() && (buf.front() == '[' || buf.front() == 'O')) {
            pop();
            if (buf.empty()) fill(25);
            if (!buf.empty()) {
                int d = pop();
                if (d == 'A') return KEY_UP;
                if (d == 'B') return KEY_DOWN;
                if (d == 'C') return KEY_RIGHT;
                if (d == 'D') return KEY_LEFT;
            }
        }
        return KEY_ESC;
    }
    return c;
}

} // namespace fr
