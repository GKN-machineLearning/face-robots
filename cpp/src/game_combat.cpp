// Combat, collision resolution, motors/springs, and enemy AI.
#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace fr {

bool Game::destroyedBy(Block* self, Block* other, bool otherPointsAtSelf, bool selfPointsAtOther,
                       std::vector<Block*>& modified,
                       std::vector<std::pair<Block*, Robot*>>& destroyed,
                       std::vector<Block*>& collected) {
    (void)collected;
    if (self->destroyed) return true;
    if (self->collectable) return false;
    if ((self->owner && !self->owner->born) || (other->owner && !other->owner->born)) return false;

    bool forwards = otherPointsAtSelf && !selfPointsAtOther;
    int impact = forwards ? other->forwardStrength : other->sideStrength;

    if (impact > self->sideStrength) {
        if (!self->modified) {
            self->oldStrength = self->resistance;
            self->modified = true;
            modified.push_back(self);
        }
        self->resistance -= impact;
    }
    if (self->resistance < 0) {
        destroyed.push_back({self, other->owner});
        return true;
    }
    return false;
}

void Game::applyMagic(Block* magic, Block* otherB) {
    if (!magic || !magic->isMagic || !otherB) return;
    Robot* victim = otherB->owner;
    if (!victim || victim == magic->owner) return;
    if (victim->alreadyMagiced) return;
    victim->alreadyMagiced = true;
    if (magic->type == "blinder") {
        victim->blindTimer = 60;
        if (victim->isEnemy) setMessage("Enemybot is blinded!", "green", 8);
        else setMessage("You've been blinded!", "red", 10);
    } else {
        victim->scrambleTimer = 80;
        if (victim->isEnemy) {
            setMessage("Enemybot is scrambled!", "green", 8);
        } else {
            scrambleOffset = (int)fxRng.seededRandom(0, 3);
            setMessage("You've been scrambled! Controls are mixed up!", "magenta", 10);
        }
    }
}

void Game::handleCollision(Robot& R, Block* myB, Block* otherB, std::vector<Block*>& modified,
                           std::vector<std::pair<Block*, Robot*>>& destroyed,
                           std::vector<Block*>& collected) {
    bool otherPointedAtMe = (otherB->pointX == -R.movX && otherB->pointY == -R.movY);
    bool mePointedAtOther = (myB->pointX == R.movX && myB->pointY == R.movY);

    bool otherDestroyed =
        destroyedBy(otherB, myB, mePointedAtOther, otherPointedAtMe, modified, destroyed, collected);
    bool thisDestroyed =
        destroyedBy(myB, otherB, otherPointedAtMe, mePointedAtOther, modified, destroyed, collected);

    // As in the JS game: the robot stops unless it destroyed the block in its way.
    // Partial damage still counts, but the robot bounces back.
    if (!otherDestroyed && !thisDestroyed) {
        R.jumpedBack = true;
        bool pairDamaged = (otherB->modified && otherB->resistance < otherB->oldStrength) ||
                           (myB->modified && myB->resistance < myB->oldStrength);
        if (!pairDamaged) {
            R.blocked = true;
            if (myB->isMagic) applyMagic(myB, otherB);
            if (otherB->isMagic) applyMagic(otherB, myB);
        }
        if (otherB->owner == nullptr && myB->type != "ladder") R.blockedByLandscape = true;
    }
}

bool Game::checkCollision(Robot& R) {
    std::vector<Block*> modified;
    std::vector<std::pair<Block*, Robot*>> destroyed;
    std::vector<Block*> collected;
    bool foundObj = false;

    for (int x = R.minX; x <= R.maxX; x++) {
        for (int y = R.minY; y <= R.maxY; y++) {
            if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) continue;
            Block* myB = R.grid[x][y];
            if (!myB) continue;
            int bx = R.myX + x, by = R.myY + y;
            if (!inArena(bx, by)) continue;
            Block* other = gameGrid[bx][by];
            if (other == nullptr || other == myB) continue;
            if (other->owner == &R) continue;
            if (other->collectable) {
                if ((!R.isEnemy || R.isThief) && myB->isBase) collected.push_back(other);
                continue;
            }
            // A ladder rests on landscape stone instead of colliding with it.
            if (myB->type == "ladder" && other->owner == nullptr) continue;
            handleCollision(R, myB, other, modified, destroyed, collected);
        }
    }

    // Objective marker: overlap with the star tile (it is drawn on floor).
    if (!R.isEnemy && land && objMarkerActive && !objectiveDone) {
        for (int x = R.minX; x <= R.maxX && !foundObj; x++) {
            for (int y = R.minY; y <= R.maxY && !foundObj; y++) {
                if (x < 0 || y < 0 || x >= R.gridSize || y >= R.gridSize) continue;
                if (!R.grid[x][y]) continue;
                if (R.myX + x == land->objX && R.myY + y == land->objY) foundObj = true;
            }
        }
    }

    // Stairs overlap.
    R.stairsHere = nullptr;
    if (land) {
        for (const Stair& s : land->stairs) {
            if (R.minX + R.myX < s.x + 2 && R.maxX + R.myX >= s.x && R.minY + R.myY < s.y + 2 &&
                R.maxY + R.myY >= s.y) {
                R.stairsHere = &s;
                break;
            }
        }
    }

    if (R.jumpedBack) {
        for (Block* b : modified) {
            if (!b->modified) continue;
            if (R.blocked) {
                // Completely blocked: undo any damage that was done in error.
                b->resistance = b->oldStrength;
            } else if (b->owner == nullptr && b->type == "obstacle") {
                recordChanged(b);
            }
            b->modified = false;
        }
        return true;
    }

    // Confirm damage.
    for (Block* b : modified) {
        if (!b->modified) continue;
        b->modified = false;
        if (b->owner == nullptr && b->type == "obstacle") recordChanged(b);
    }

    // Destroy blocks that lost the exchange.
    for (auto& p : destroyed) {
        if (p.first->destroyed) continue;
        destroyBlock(p.first, true);
    }

    // Collect blocks we moved over.
    for (Block* c : collected) {
        if (c->destroyed) continue;
        if (!inArena(c->x, c->y) || gameGrid[c->x][c->y] != c) continue;
        if (R.isThief) thiefTakeBlock(R, c);
        else collectBlock(R, c);
    }

    if (foundObj && !objectiveDone) {
        std::string done = objectiveText(currentObjective);
        completeObjective();
        setMessage("Objective complete: " + done, "gold", 14);
    }
    return false;
}

bool Game::strikeBlock(Block* attacker, int dx, int dy, Block* target) {
    if (!target || target->destroyed) return true;
    if (target->collectable) return false;
    bool pointsAt = (attacker->pointX == dx && attacker->pointY == dy);
    int impact = pointsAt ? attacker->forwardStrength : attacker->sideStrength;
    if (impact <= 0) return false;
    if (impact > target->sideStrength) {
        target->oldStrength = target->resistance;
        target->modified = true;
        target->resistance -= impact;
    }
    if (target->resistance < 0) {
        destroyBlock(target, true);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Specials: springs and motors
// ---------------------------------------------------------------------------

bool Game::slideArm(Robot& R, std::vector<Block*> arm, int dx, int dy, int steps) {
    if ((dx == 0 && dy == 0) || arm.empty()) return false;
    std::vector<Block*> moving;
    for (Block* b : arm) {
        if (!b || b->destroyed || b->projectile) continue;
        if (b->x < 0 || b->y < 0 || b->x >= R.gridSize || b->y >= R.gridSize) continue;
        if (R.grid[b->x][b->y] != b) continue;
        moving.push_back(b);
    }
    if (moving.empty()) return false;
    int n = (int)moving.size();
    std::vector<int> ox(n), oy(n), cx(n), cy(n);
    for (int i = 0; i < n; i++) {
        ox[i] = moving[i]->x;
        oy[i] = moving[i]->y;
        cx[i] = R.myX + ox[i];
        cy[i] = R.myY + oy[i];
        R.grid[ox[i]][oy[i]] = nullptr;
        moving[i]->projectile = true;
    }
    recomputeBounds(R);
    for (int i = 0; i < n; i++)
        if (inArena(cx[i], cy[i]) && gameGrid[cx[i]][cy[i]] == moving[i]) gameGrid[cx[i]][cy[i]] = nullptr;

    auto isMovingBlock = [&](Block* t) {
        for (Block* m : moving)
            if (m == t) return true;
        return false;
    };

    int movedOut = 0;
    for (int s = 0; s < steps; s++) {
        bool blockedHit = false;
        for (int i = 0; i < n; i++) {
            if (moving[i]->destroyed) continue;
            int nx = cx[i] + dx, ny = cy[i] + dy;
            if (!inArena(nx, ny)) {
                blockedHit = true;
                continue;
            }
            Block* t = gameGrid[nx][ny];
            if (!t) continue;
            if (isMovingBlock(t)) continue;
            if (t->owner == &R) continue; // pass through own body
            if (t->collectable) continue;
            bool destroyed = strikeBlock(moving[i], dx, dy, t);
            if (!destroyed) blockedHit = true;
        }
        if (blockedHit) break;

        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed && inArena(cx[i], cy[i]) && gameGrid[cx[i]][cy[i]] == moving[i])
                gameGrid[cx[i]][cy[i]] = nullptr;
        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed) {
                cx[i] += dx;
                cy[i] += dy;
            }
        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed && inArena(cx[i], cy[i])) gameGrid[cx[i]][cy[i]] = moving[i];
        movedOut++;
    }

    // Return to the start position.
    for (int s = 0; s < movedOut; s++) {
        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed && inArena(cx[i], cy[i]) && gameGrid[cx[i]][cy[i]] == moving[i])
                gameGrid[cx[i]][cy[i]] = nullptr;
        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed) {
                cx[i] -= dx;
                cy[i] -= dy;
            }
        for (int i = 0; i < n; i++)
            if (!moving[i]->destroyed && inArena(cx[i], cy[i])) gameGrid[cx[i]][cy[i]] = moving[i];
    }

    // Reattach surviving blocks to the robot.
    for (int i = 0; i < n; i++) {
        if (moving[i]->destroyed) continue;
        Block* b = moving[i];
        b->projectile = false;
        R.grid[ox[i]][oy[i]] = b;
        b->x = ox[i];
        b->y = oy[i];
    }
    recomputeBounds(R);
    setupWeapons(R);
    updateGrid(R, false);

    // Record the slide so a graphical front end can animate the arm out and back.
    if (movedOut > 0) {
        ArmSlide rec;
        rec.owner = &R;
        rec.dx = dx;
        rec.dy = dy;
        rec.steps = movedOut;
        rec.seq = ++armSlideSeq;
        for (int i = 0; i < n; i++) {
            if (moving[i]->destroyed) continue;
            rec.blocks.push_back(moving[i]);
            rec.homeX.push_back(ox[i]);
            rec.homeY.push_back(oy[i]);
        }
        if (!rec.blocks.empty()) armSlides.push_back(std::move(rec));
    }
    return movedOut > 0;
}

bool Game::fireSpring(Robot& R, Block* spring) {
    Block* w = spring->weapon;
    if (!w || w->destroyed) {
        setMessage("Spring has no weapon to spring!", "red", 8);
        return false;
    }
    int dx = 0, dy = 0;
    int ax = w->x - spring->x, ay = w->y - spring->y;
    if (std::abs(ax) + std::abs(ay) == 1) {
        dx = ax;
        dy = ay;
    } else {
        dx = spring->pointX;
        dy = spring->pointY;
    }
    if (dx == 0 && dy == 0) {
        setMessage("Spring is not pointing anywhere.", "red", 8);
        return false;
    }
    int steps = std::max(1, spring->quantity);
    bool ok = slideArm(R, {w}, dx, dy, steps);
    if (ok && !R.isEnemy) {
        setMessage("Spring fired! (" + std::to_string(spring->quantity) + " spring" +
                       (spring->quantity > 1 ? "s" : "") + ")",
                   "cyan", 6);
    }
    return ok;
}

void Game::motorArm(Robot& R, Block* motor, std::vector<Block*>& arm, int& dx, int& dy, int& steps) {
    arm.clear();
    dx = 0;
    dy = 0;
    steps = 0;
    if (!motor) return;
    const int n = R.gridSize;
    static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    // Connected components of the robot grid without the motor cell.
    std::vector<std::vector<int>> comp(n, std::vector<int>(n, -1));
    int ncomp = 0;
    for (int x = 0; x < n; x++) {
        for (int y = 0; y < n; y++) {
            if (!R.grid[x][y] || R.grid[x][y] == motor || comp[x][y] >= 0) continue;
            std::vector<std::pair<int, int>> st;
            st.push_back({x, y});
            comp[x][y] = ncomp;
            while (!st.empty()) {
                auto [cx, cy] = st.back();
                st.pop_back();
                for (auto& d : dd) {
                    int nx = cx + d[0], ny = cy + d[1];
                    if (nx < 0 || ny < 0 || nx >= n || ny >= n) continue;
                    if (!R.grid[nx][ny] || R.grid[nx][ny] == motor || comp[nx][ny] >= 0) continue;
                    comp[nx][ny] = ncomp;
                    st.push_back({nx, ny});
                }
            }
            ncomp++;
        }
    }
    int heartComp = -1;
    if (R.heartX >= 0 && R.heartY >= 0 && R.heartX < n && R.heartY < n) heartComp = comp[R.heartX][R.heartY];

    // The arm is the part of the robot next to the motor that does not contain the heart.
    std::vector<int> armComps;
    for (auto& d : dd) {
        int nx = motor->x + d[0], ny = motor->y + d[1];
        if (nx < 0 || ny < 0 || nx >= n || ny >= n) continue;
        if (!R.grid[nx][ny] || R.grid[nx][ny] == motor) continue;
        int c = comp[nx][ny];
        if (c < 0 || c == heartComp) continue;
        if (std::find(armComps.begin(), armComps.end(), c) == armComps.end()) armComps.push_back(c);
        if (dx == 0 && dy == 0) {
            dx = d[0];
            dy = d[1];
        }
    }
    for (int x = 0; x < n; x++)
        for (int y = 0; y < n; y++) {
            Block* b = R.grid[x][y];
            if (!b || b == motor) continue;
            if (std::find(armComps.begin(), armComps.end(), comp[x][y]) != armComps.end()) arm.push_back(b);
        }
    if (arm.empty() || (dx == 0 && dy == 0)) {
        arm.clear();
        dx = 0;
        dy = 0;
        return;
    }
    // Runway: base blocks behind the motor, toward the heart.
    int cx = motor->x - dx, cy = motor->y - dy;
    while (cx >= 0 && cy >= 0 && cx < n && cy < n && R.grid[cx][cy] && R.grid[cx][cy]->isBase && steps < 8) {
        steps++;
        cx -= dx;
        cy -= dy;
    }
}

bool Game::fireMotor(Robot& R, Block* motor) {
    std::vector<Block*> arm;
    int dx = 0, dy = 0, steps = 0;
    motorArm(R, motor, arm, dx, dy, steps);
    if (arm.empty()) {
        if (!R.isEnemy) setMessage("Motor has nothing to push!", "red", 8);
        return false;
    }
    if (steps == 0) {
        if (!R.isEnemy) setMessage("Motor has no runway behind it - it can't move!", "red", 10);
        return false;
    }
    bool ok = slideArm(R, arm, dx, dy, steps);
    if (ok) {
        if (!R.isEnemy) {
            setMessage("Motor fired! (" + std::to_string(steps) + " squares)", "cyan", 6);
            checkObjectiveEvents("motor");
        }
    }
    return ok;
}

bool Game::fireSelected(Robot& R) {
    if (R.motors.empty()) {
        if (!R.isEnemy) setMessage("You have no motor or spring to fire!", "red", 8);
        return false;
    }
    if (R.selectedMotorInd < 0 || R.selectedMotorInd >= (int)R.motors.size()) R.selectedMotorInd = 0;
    Block* m = R.motors[R.selectedMotorInd];
    if (!m || m->destroyed) {
        setupWeapons(R);
        return false;
    }
    if (m->type == "spring") return fireSpring(R, m);
    return fireMotor(R, m);
}

// ---------------------------------------------------------------------------
// Enemy AI
// ---------------------------------------------------------------------------

bool Game::hasKnifeDir(const Robot& R, int dx, int dy) const {
    for (Block* w : R.weapons)
        if (w && w->pointX == dx && w->pointY == dy) return true;
    return false;
}

int Game::bestKnifeRotation(const Robot& R, int dx, int dy) const {
    if (R.weapons.empty()) return 0;
    auto score = [&](int rot) {
        int s = 0;
        for (Block* w : R.weapons) {
            int px = w->pointX, py = w->pointY;
            rotatedDir(px, py, rot);
            if (px == dx && py == dy) s += 100;
            else s += px * dx + py * dy;
        }
        return s;
    };
    int sp = score(1), sm = score(-1);
    if (sp == sm) return 0;
    return (sp > sm) ? 1 : -1;
}

void Game::enemyThink(Robot& E) {
    if (!E.alive || E.dead || !land) return;
    if (player.dead || !player.alive || player.isEditing) {
        E.movX = E.movY = 0;
        return;
    }

    if (E.blindTimer > 0) {
        // Blinded: stumble in a random direction now and then.
        if (E.aiThink % 3 == 0) {
            int dir = (int)fxRng.seededRandom(0, 3);
            int mx = 0, my = 0;
            if (dir == 0) mx = -1;
            else if (dir == 1) my = -1;
            else if (dir == 2) mx = 1;
            else my = 1;
            E.hasWillMove = true;
            E.willMoveX = mx;
            E.willMoveY = my;
        }
        E.aiThink++;
        return;
    }

    // Motor enemy: fire a motor when the player lines up with its arm.
    if (!E.motors.empty() && E.aiMotorCooldown == 0 && player.alive && !player.dead) {
        int hx = E.myX + E.heartX, hy = E.myY + E.heartY;
        for (Block* m : E.motors) {
            if (!m || m->destroyed || m->type != "motor") continue;
            std::vector<Block*> arm;
            int dx = 0, dy = 0, steps = 0;
            motorArm(E, m, arm, dx, dy, steps);
            if (arm.empty() || steps == 0) continue;
            int px = dx != 0 ? E.myX + m->x : hx;
            int py = dy != 0 ? E.myY + m->y : hy;
            bool aligned = false;
            int dist = 0;
            if (dx != 0) {
                aligned = py > player.myY + player.minY && py < player.myY + player.maxY;
                dist = dx > 0 ? (player.myX + player.minX) - px : px - (player.myX + player.maxX);
            } else {
                aligned = px > player.myX + player.minX && px < player.myX + player.maxX;
                dist = dy > 0 ? (player.myY + player.minY) - py : py - (player.myY + player.maxY);
            }
            if (!aligned || dist <= 0) continue;
            double p = std::min(0.8, std::max(0.05, 3.0 / (double)std::max(1, dist)));
            if (fxRng.seededRandomDouble(0, 1) < p) {
                if (fireMotor(E, m)) {
                    E.aiMotorCooldown = 12;
                    setMessage("Enemy motor fired!", "red", 8);
                    break;
                }
            }
        }
    }

    int tx = (player.myX + player.heartX) - (E.myX + E.heartX);
    int ty = (player.myY + player.heartY) - (E.myY + E.heartY);
    int desiredX = 0, desiredY = 0;
    if (E.aiStrafeTicks > 0) {
        E.aiStrafeTicks--;
        desiredX = E.aiStrafeX;
        desiredY = E.aiStrafeY;
    } else if (std::abs(tx) >= std::abs(ty)) {
        desiredX = tx > 0 ? 1 : (tx < 0 ? -1 : 0);
        desiredY = 0;
        if (desiredX == 0) desiredY = ty >= 0 ? 1 : -1;
    } else {
        desiredY = ty > 0 ? 1 : (ty < 0 ? -1 : 0);
        desiredX = 0;
        if (desiredY == 0) desiredX = tx >= 0 ? 1 : -1;
    }

    // Blocked last turn: pick a new sideways direction (perpendicular to the current one),
    // preferring a side that is free, and keep it for a few turns.
    bool ignoreBlocked = (difficulty > 0.0 && fxRng.seededRandomDouble(0, 1) < difficulty);
    if ((E.blocked || E.blockedByLandscape) && !ignoreBlocked) {
        auto freeAhead = [&](int mx, int my) {
            int ax = E.myX + E.heartX + mx * ((E.maxX - E.minX) / 2 + 2);
            int ay = E.myY + E.heartY + my * ((E.maxY - E.minY) / 2 + 2);
            if (!inArena(ax, ay)) return false;
            Block* c = gameGrid[ax][ay];
            return c == nullptr || c->owner == &E;
        };
        int px = -desiredY, py = desiredX;
        if (px == 0 && py == 0) { px = 1; py = 0; }
        int sx = 0, sy = 0;
        bool okP = freeAhead(px, py), okN = freeAhead(-px, -py);
        if (okP && !okN) { sx = px; sy = py; }
        else if (okN && !okP) { sx = -px; sy = -py; }
        else if (okP && okN) {
            bool flip = (E.aiThink % 2) == 1;
            sx = flip ? -px : px;
            sy = flip ? -py : py;
        } else if (freeAhead(-desiredX, -desiredY)) {
            // Both sides blocked: back away.
            sx = -desiredX; sy = -desiredY;
        } else {
            sx = px; sy = py;
        }
        E.aiThink++;
        E.aiStrafeX = sx;
        E.aiStrafeY = sy;
        E.aiStrafeTicks = 3 + (E.aiThink % 3);
        desiredX = sx;
        desiredY = sy;
    } else if (E.aiStrafeTicks == 0) {
        E.aiStrafeX = E.aiStrafeY = 0;
    }

    // Rotate so that a knife points where the enemy wants to go.
    if (!hasKnifeDir(E, desiredX, desiredY)) {
        int rot = bestKnifeRotation(E, desiredX, desiredY);
        if (rot != 0 && E.aiThink < 5) {
            E.aiThink++;
            E.willRotate = rot;
            return;
        }
    }
    E.aiThink = 0;
    E.hasWillMove = true;
    E.willMoveX = desiredX;
    E.willMoveY = desiredY;
}

} // namespace fr
