#include "render_gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fr {

namespace {

struct AssetEntry {
    const char* id;
    const char* file;
};

// Texture id -> file under images/. The ids follow the element ids in index.html.
const AssetEntry kAssets[] = {
    {"wall", "block.png"},
    {"wallMid", "blockMid.png"},
    {"wallDark", "blockDark.png"},
    {"knife", "knife.png"},
    {"motor", "motor.png"},
    {"motorBroke", "motorBroke.png"},
    {"spring", "spring.png"},
    {"springblock", "springblock.png"},
    {"fan", "fan.png"},
    {"ladder", "ladder.png"},
    {"crystal", "crystal.png"},
    {"blinder", "blinder.png"},
    {"scrambler", "scrambler.png"},
    {"chain", "chain.png"},
    {"chainDark", "chainDark.png"},
    {"obstacle", "stoneSmall.png"},
    {"heart", "heart.png"},
    {"bomb", "bomb.png"},
    {"stairs", "stairs2.png"},
    {"spawn", "spawnsite.png"},
    {"objective", "objective.png"},
    {"objective2", "objective2.png"},
    {"delete", "delete.png"},
    {"arrow", "Arrow.png"},
    {"hook", "hook.png"},
    {"hand", "hand.png"},
    {"handClosed", "handClosed.png"},
    {"grass", "grass.png"}, // 800x800 copy of grass.jpg; raylib cannot read the progressive grass.jpg
    {"goodface", "faces/goodface.png"},
    {"goodfaceDead", "faces/goodfaceDead.png"},
    {"goodfaceHurt", "faces/goodfaceHurt.png"},
    {"goodfaceUp", "faces/goodfaceUp.png"},
    {"goodfaceDown", "faces/goodfaceDown.png"},
    {"goodfaceLeft", "faces/goodfaceLeft.png"},
    {"goodfaceRight", "faces/goodfaceRight.png"},
    {"goodfaceConfused", "faces/goodfaceConfused.png"},
    {"goodfaceBlind", "faces/goodfaceBlind.png"},
    {"badface", "faces/badface.png"},
    {"badfaceIgnore", "faces/badfaceIgnore.png"},
    {"badfaceDead", "faces/badfaceDead.png"},
    {"badfaceHurt", "faces/badfaceHurt.png"},
    {"badfaceUp", "faces/badfaceUp.png"},
    {"badfaceDown", "faces/badfaceDown.png"},
    {"badfaceLeft", "faces/badfaceLeft.png"},
    {"badfaceRight", "faces/badfaceRight.png"},
    {"badfaceScared", "faces/badfaceScared.png"},
    {"badfaceConfused", "faces/badfaceConfused.png"},
    {"badfaceBlind", "faces/badfaceBlind.png"},
    {"thiefFace", "faces/thief.png"},
    {"thiefScared", "faces/thiefScared.png"},
};

// Message colours use the names from the terminal version.
Color colorOf(const std::string& name) {
    if (name == "red") return Color{255, 90, 90, 255};
    if (name == "gold") return Color{255, 215, 0, 255};
    if (name == "yellow") return Color{255, 255, 80, 255};
    if (name == "cyan") return Color{110, 220, 255, 255};
    if (name == "blue") return Color{110, 160, 255, 255};
    if (name == "magenta" || name == "purple") return Color{230, 120, 255, 255};
    if (name == "black") return Color{20, 20, 20, 255};
    if (name == "white") return RAYWHITE;
    return Color{120, 235, 120, 255}; // green
}

// Inventory type -> sprite id.
std::string invSpriteId(const std::string& type) {
    if (type == "spring") return "springblock";
    return type; // wall, knife, motor, crystal, fan, blinder, ladder, chain, scrambler, heart, obstacle
}

// Rotation (degrees, clockwise) that turns a left-pointing sprite into the block's pointing direction.
// The browser game uses the same angles (blocks/block.js, getPoints).
float pointRotation(const Block* b) {
    if (b->pointX == 1) return 180.0f;
    if (b->pointY == -1) return 90.0f;
    if (b->pointY == 1) return 270.0f;
    return 0.0f;
}

std::string blockSpriteId(const Block* b) {
    const Robot* owner = b->owner;
    bool enemyOwned = owner && owner->isEnemy;
    if (b->type == "wall") return b->collectable ? "wallMid" : (enemyOwned ? "wallDark" : "wall");
    if (b->type == "spring") return "springblock";
    if (b->type == "chain") return enemyOwned ? "chainDark" : "chain";
    return b->type; // knife, motor, fan, ladder, crystal, blinder, scrambler, obstacle, bomb
}

// Pixel offset that pulls a robot back toward its old cell while the current tick plays.
void robotDrawOffset(const Game& g, const AnimState& anim, const Robot* R, float& ox, float& oy) {
    if (R && anim.climb.owner == R) return; // the climb animation sets the whole pose
    float inv = 1.0f - anim.alpha;
    if (R == &g.player) {
        ox += anim.playerFromDx * inv * TILE;
        oy += anim.playerFromDy * inv * TILE;
    } else if (g.enemyExists && R == &g.enemy) {
        ox += anim.enemyFromDx * inv * TILE;
        oy += anim.enemyFromDy * inv * TILE;
    }
}

// Drawn turn pose of a robot for the current frame (all zero when no turn is playing).
struct RobotPose {
    bool turning = false;
    float pivotX = 0.0f, pivotY = 0.0f;   // world pixels of the heart cell center (new pose)
    float angle = 0.0f;                   // robot rotation, degrees clockwise (0 = at rest)
    float faceAngle = 0.0f;               // face rotation, degrees clockwise (0 = upright)
    float shiftX = 0.0f, shiftY = 0.0f;   // position shift, pixels (0 = at the new pose)
};

RobotPose robotPose(const Game& g, const AnimState& anim, const Robot* R) {
    RobotPose p;
    p.pivotX = (R->myX + R->heartX + 0.5f) * TILE;
    p.pivotY = (R->myY + R->heartY + 0.5f) * TILE;
    if (anim.turns.empty()) return p;
    const double T = g.tickSeconds > 0.0 ? g.tickSeconds : 0.16;
    const double HALF_PI = 1.5707963267948966;
    // Use the newest turn for this robot.
    const AnimState::Turn* turn = nullptr;
    for (const AnimState::Turn& t : anim.turns)
        if (t.owner == R) turn = &t;
    if (!turn) return p;
    const AnimState::Turn& t = *turn;
    p.turning = true;
    if (!t.ok) {
        // Blocked turn: the robot turns part way (about a third of a quarter turn) and turns back.
        if (t.t < T) {
            double p1 = std::max(0.0, std::min(1.0, t.t / T));
            p.angle = 32.0f * t.rotation * (float)std::sin(3.14159265358979323846 * p1);
            p.faceAngle = p.angle;
        }
        return p;
    }
    if (t.t < T) {
        // Robot turn: ease out from the old facing to the new facing.
        double p1 = std::max(0.0, std::min(1.0, t.t / T));
        double e = std::sin(p1 * HALF_PI); // easeOutSine, the fabric.js default
        p.angle = -90.0f * t.rotation * (float)(1.0 - e);
        p.faceAngle = p.angle;
        p.shiftX = t.shiftX * (float)(1.0 - p1) * TILE;
        p.shiftY = t.shiftY * (float)(1.0 - p1) * TILE;
    } else {
        // Face spins back upright (shortest way) over the next tick, easeInSine.
        double p2 = std::max(0.0, std::min(1.0, (t.t - T) / T));
        p.faceAngle = -90.0f * t.rotation * (float)std::cos(p2 * HALF_PI);
        if (p2 >= 1.0) {
            p.turning = false;
            p.faceAngle = 0.0f;
        }
    }
    return p;
}

// Move a drawn cell position (screen pixels, top-left) for the robot's turn: rotate it around the
// heart cell center and add the turn's position shift. extraRot gets the sprite rotation to add.
void applyTurn(const Game& g, const AnimState& anim, const Robot* R, float camX, float camY, float& sx,
               float& sy, float& extraRot) {
    if (!R || anim.turns.empty()) return;
    RobotPose pose = robotPose(g, anim, R);
    if (!pose.turning) return;
    if (pose.angle != 0.0f) {
        float pvx = pose.pivotX - camX, pvy = pose.pivotY - camY;
        float cxs = sx + TILE * 0.5f, cys = sy + TILE * 0.5f;
        float dx = cxs - pvx, dy = cys - pvy;
        float a = pose.angle * 0.017453292519943295f;
        float ca = std::cos(a), sa = std::sin(a);
        sx = pvx + ca * dx - sa * dy - TILE * 0.5f;
        sy = pvy + sa * dx + ca * dy - TILE * 0.5f;
        extraRot += pose.angle;
    }
    sx += pose.shiftX;
    sy += pose.shiftY;
}

// Drawn body pose of the player during the stair animation.
struct StairPose {
    bool active = false;
    float hx = 0.0f, hy = 0.0f; // heart center of the body at rest, world pixels
    float cx = 0.0f, cy = 0.0f; // drawn heart center, world pixels
    float angle = 0.0f;         // degrees clockwise
    float scale = 1.0f;
};

StairPose stairPose(const AnimState& anim, const Robot* R) {
    StairPose p;
    if (!anim.stair.owner || R != anim.stair.owner) return p;
    p.active = true;
    p.hx = (R->myX + R->heartX + 0.5f) * TILE;
    p.hy = (R->myY + R->heartY + 0.5f) * TILE;
    double dur = anim.stair.duration > 0.0f ? anim.stair.duration : 1.024;
    double prog = std::max(0.0, std::min(1.0, anim.stair.t / dur));
    double e = std::sin(prog * 1.5707963267948966); // easeOutSine, the fabric.js default
    p.cx = anim.stair.fromX + (anim.stair.toX - anim.stair.fromX) * (float)e;
    p.cy = anim.stair.fromY + (anim.stair.toY - anim.stair.fromY) * (float)e;
    p.angle = 1800.0f * (float)e; // 360 * stairRotations (5), clockwise
    p.scale = anim.stair.phase == 0 ? 1.0f - 0.9f * (float)e : 0.1f + 0.9f * (float)e;
    return p;
}

// Move a drawn cell (screen pixels, top-left of a TILE x TILE cell) for the stair animation: scale
// and rotate it about the drawn heart center. It replaces the cell position. scale gets the size.
void applyStair(const AnimState& anim, const Robot* R, float camX, float camY, float& sx, float& sy,
                float& extraRot, float& scale) {
    StairPose sp = stairPose(anim, R);
    if (!sp.active) return;
    float dx = (sx + TILE * 0.5f - (sp.hx - camX)) * sp.scale;
    float dy = (sy + TILE * 0.5f - (sp.hy - camY)) * sp.scale;
    float a = sp.angle * 0.017453292519943295f;
    float ca = std::cos(a), sa = std::sin(a);
    sx = (sp.cx - camX) + ca * dx - sa * dy - TILE * 0.5f;
    sy = (sp.cy - camY) + sa * dx + ca * dy - TILE * 0.5f;
    extraRot += sp.angle;
    scale = sp.scale;
}

// Drawn pose of a robot during the ladder climb flip (all zero when no climb is playing).
struct ClimbPose {
    bool active = false;
    float newCx = 0.0f, newCy = 0.0f;   // post-climb heart center, world pixels
    float cx = 0.0f, cy = 0.0f;         // drawn heart center, world pixels
    float scaleX = 1.0f, scaleY = 1.0f; // flip scale; negative mirrors that axis
    bool flipX = false, flipY = false;
};

ClimbPose climbPose(const Game& g, const AnimState& anim, const Robot* R) {
    ClimbPose p;
    if (!anim.climb.owner || R != anim.climb.owner) return p;
    const AnimState::Climb& c = anim.climb;
    p.active = true;
    p.newCx = (R->myX + R->heartX + 0.5f) * TILE;
    p.newCy = (R->myY + R->heartY + 0.5f) * TILE;
    const double dur = g.tickSeconds > 0.0 ? g.tickSeconds : 0.16;
    const double HALF_PI = 1.5707963267948966;
    double prog = std::max(0.0, std::min(1.0, c.t / dur));
    bool horiz = c.dirX != 0;
    if (c.blocked) {
        // No room to climb: flip part way toward the wall, then back (browser partialMove 0.8..0.99).
        const float partial = c.partial;
        double q = prog < 0.5 ? prog * 2.0 : (1.0 - prog) * 2.0;
        q = std::sin(q * HALF_PI); // easeOutSine, the fabric.js default
        float s = 1.0f - (1.0f + partial) * (float)q;
        p.cx = p.newCx + c.dirX * partial * (float)q * TILE;
        p.cy = p.newCy + c.dirY * partial * (float)q * TILE;
        if (horiz) p.scaleX = s;
        else p.scaleY = s;
    } else {
        // Climb: slide from the old cell to the new cell while flipping across the other axis.
        double e = std::sin(prog * HALF_PI);
        float s = 2.0f * (float)e - 1.0f;
        p.cx = c.fromX + (p.newCx - c.fromX) * (float)e;
        p.cy = c.fromY + (p.newCy - c.fromY) * (float)e;
        if (horiz) p.scaleX = s;
        else p.scaleY = s;
    }
    p.flipX = p.scaleX < 0.0f;
    p.flipY = p.scaleY < 0.0f;
    return p;
}

// Move a drawn cell for the climb flip: scale its offset from the heart across the flip axis
// and squash the sprite on that axis. flipX/flipY tell drawCell to mirror the sprite.
void applyClimb(const Game& g, const AnimState& anim, const Robot* R, float camX, float camY, float& sx,
                float& sy, bool& flipX, bool& flipY, float& squashX, float& squashY) {
    ClimbPose cp = climbPose(g, anim, R);
    if (!cp.active) return;
    float cxw = sx + TILE * 0.5f + camX;
    float cyw = sy + TILE * 0.5f + camY;
    float dx = (cxw - cp.newCx) * cp.scaleX;
    float dy = (cyw - cp.newCy) * cp.scaleY;
    sx = cp.cx + dx - camX - TILE * 0.5f;
    sy = cp.cy + dy - camY - TILE * 0.5f;
    flipX = cp.flipX;
    flipY = cp.flipY;
    squashX = std::fabs(cp.scaleX);
    squashY = std::fabs(cp.scaleY);
}

} // namespace

bool GuiRenderer::load(const std::string& imagesDir) {
    bool allOk = true;
    for (const AssetEntry& e : kAssets) {
        std::string path = imagesDir + e.file;
        Texture2D t = LoadTexture(path.c_str());
        if (t.id == 0) {
            TraceLog(LOG_WARNING, "Face Robots: missing texture %s", path.c_str());
            allOk = false;
            continue;
        }
        if (std::strcmp(e.id, "grass") == 0)
            SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
        else
            SetTextureFilter(t, TEXTURE_FILTER_POINT); // crisp pixel art
        tex[e.id] = t;
    }
    return allOk;
}

void GuiRenderer::unload() {
    for (auto& kv : tex) UnloadTexture(kv.second);
    tex.clear();
}

const Texture2D* GuiRenderer::get(const std::string& id) const {
    auto it = tex.find(id);
    return it == tex.end() ? nullptr : &it->second;
}

void GuiRenderer::sprite(const std::string& id, float cx, float cy, float w, float h, float rotation,
                         Color tint, bool flipX, bool flipY) const {
    const Texture2D* t = get(id);
    if (!t) return;
    if (w < 0.0f) w = 0.0f;
    if (h < 0.0f) h = 0.0f;
    if (w < 0.5f || h < 0.5f) return; // fully squashed by a flip in progress
    Rectangle src{0.0f, 0.0f, (float)t->width, (float)t->height};
    // raylib flips a texture on a negative source width (not height). A vertical flip is a
    // horizontal flip plus a half turn, so the sprite can mirror on either axis.
    if (flipX && flipY) {
        rotation += 180.0f;
    } else if (flipX || flipY) {
        src.x = (float)t->width;
        src.width = -(float)t->width;
        if (flipY) rotation += 180.0f;
    }
    Rectangle dst{cx, cy, w, h};
    DrawTexturePro(*t, src, dst, {w * 0.5f, h * 0.5f}, rotation, tint);
}

void GuiRenderer::label(const char* text, float x, float y, float size, Color color) {
    Font font = GetFontDefault();
    DrawTextEx(font, text, {x + 2.0f, y + 2.0f}, size, 1.0f, Color{0, 0, 0, 210});
    DrawTextEx(font, text, {x, y}, size, 1.0f, color);
}

void GuiRenderer::drawCell(const Block* b, float sx, float sy, float extraRotation, float scale,
                           bool flipX, bool flipY, float squashX, float squashY) const {
    float cx = sx + TILE * 0.5f, cy = sy + TILE * 0.5f;
    Color tint = WHITE;
    if (b->type == "obstacle") {
        // Weaker stone looks darker (same idea as the terminal shading).
        float ratio = b->origStrength > 0 ? (float)b->resistance / (float)b->origStrength : 0.0f;
        ratio = std::max(0.0f, std::min(1.0f, ratio));
        unsigned char k = (unsigned char)(105 + 150 * ratio);
        tint = Color{k, k, k, 255};
    }
    // A mirrored sprite needs the opposite rotation: mirror(R(a)) = R(-a)(mirror).
    float rot = pointRotation(b) + extraRotation;
    if (flipX != flipY) rot = -rot;
    sprite(blockSpriteId(b), cx, cy, TILE * scale * squashX, TILE * scale * squashY, rot, tint, flipX, flipY);
    if (b->owner && b->owner->isEnemy && !b->owner->born)
        DrawRectangle((int)sx, (int)sy, (int)TILE, (int)TILE, Color{255, 0, 0, 70});
}

void GuiRenderer::drawFace(const Game& g, const AnimState& anim, const Robot& R, float camX, float camY) const {
    if (R.gridSize <= 0 || !R.heart) return;
    int ax = R.myX + R.heartX, ay = R.myY + R.heartY;
    std::string face;
    if (R.dead) {
        face = R.isThief ? "thiefScared" : (R.isEnemy ? "badfaceDead" : "goodfaceDead");
    } else if (R.isThief) {
        face = R.hurtFlash > 0 ? "thiefScared" : "thiefFace";
    } else if (R.isEnemy) {
        static const char* dirs[4] = {"badfaceRight", "badfaceDown", "badfaceLeft", "badfaceUp"};
        if (!R.born) face = "badfaceIgnore";
        else if (R.hurtFlash > 0) face = "badfaceHurt";
        else if (R.blindTimer > 0) face = "badfaceBlind";
        else if (R.scrambleTimer > 0) face = "badfaceConfused";
        else face = dirs[((R.facing % 4) + 4) % 4];
    } else {
        static const char* dirs[4] = {"goodfaceLeft", "goodfaceUp", "goodfaceRight", "goodfaceDown"};
        if (R.hurtFlash > 0) face = "goodfaceHurt";
        else if (R.blindTimer > 0) face = "goodfaceBlind";
        else if (R.scrambleTimer > 0) face = "goodfaceConfused";
        else face = dirs[((R.facing % 4) + 4) % 4];
    }
    StairPose sp = stairPose(anim, &R);
    if (sp.active) {
        // On the stairs: the face turns and shrinks with the robot, at the drawn heart center.
        sprite(face, sp.cx - camX, sp.cy - camY, TILE * sp.scale, TILE * 1.5f * sp.scale, sp.angle);
        return;
    }
    ClimbPose cp = climbPose(g, anim, &R);
    if (cp.active) {
        // Climbing: the face flips and squashes with the robot, at the drawn heart center.
        sprite(face, cp.cx - camX, cp.cy - camY, TILE * std::fabs(cp.scaleX),
               TILE * 1.5f * std::fabs(cp.scaleY), 0.0f, WHITE, cp.flipX, cp.flipY);
        return;
    }
    float ox = 0.0f, oy = 0.0f;
    robotDrawOffset(g, anim, &R, ox, oy);
    RobotPose pose = robotPose(g, anim, &R);
    // The face center is the heart cell center, so a turn rotation spins the face in place.
    float cx = (ax + 0.5f) * TILE - camX + ox + pose.shiftX;
    float cy = (ay + 0.5f) * TILE - camY + oy + pose.shiftY;
    sprite(face, cx, cy, TILE, TILE * 1.5f, pose.faceAngle);
}

// Draw a spin arrow centred at (cx, cy) in screen pixels. spinDir +1 draws clockwise, -1
// anticlockwise. The shape is halfway between a circular arc and a straight chord arrow, so the
// turn direction is easy to see. turns > 1 is marked with a small "x2".
static void drawArcArrow(float cx, float cy, float r, int spinDir, float sweepDeg, float thick, Color col,
                        int turns) {
    if (spinDir == 0) spinDir = -1;
    const float startDeg = -135.0f * spinDir;
    const float endDeg = startDeg + sweepDeg * spinDir;
    const float rad = 0.017453292519943295f;
    const float w = 0.5f; // 0 = pure arc, 1 = straight chord
    const float r0 = r * 1.20f, r1 = r * 0.95f;
    const float a0 = startDeg * rad, a1 = endDeg * rad;
    Vector2 p0{cx + std::cos(a0) * r0, cy + std::sin(a0) * r0};
    Vector2 p1{cx + std::cos(a1) * r1, cy + std::sin(a1) * r1};
    auto pointAt = [&](float t) {
        float a = (startDeg + (endDeg - startDeg) * t) * rad;
        float rr = r0 + (r1 - r0) * t; // slight spiral inward
        Vector2 arc{cx + std::cos(a) * rr, cy + std::sin(a) * rr};
        Vector2 chord{p0.x + (p1.x - p0.x) * t, p0.y + (p1.y - p0.y) * t};
        return Vector2{arc.x * (1.0f - w) + chord.x * w, arc.y * (1.0f - w) + chord.y * w};
    };
    const int segs = 40;
    Vector2 prev{-1.0f, -1.0f}, nearEnd{p1.x, p1.y};
    for (int i = 0; i <= segs; i++) {
        float t = (float)i / segs;
        Vector2 p = pointAt(t);
        if (i > 0) DrawLineEx(prev, p, thick * (0.55f + 0.70f * t), col);
        if (i == segs - 1) nearEnd = p;
        prev = p;
    }
    // Big bright yellow arrowhead at the end of the arrow, pointing along its tangent.
    Vector2 end = prev;
    Vector2 tang{end.x - nearEnd.x, end.y - nearEnd.y};
    float tl = std::sqrt(tang.x * tang.x + tang.y * tang.y);
    if (tl < 0.001f) tang = Vector2{1.0f, 0.0f};
    else tang = Vector2{tang.x / tl, tang.y / tl};
    Vector2 nrm{-tang.y, tang.x};
    float hl = std::max(26.0f, r * 1.10f), hw = std::max(17.0f, r * 0.62f);
    Vector2 tip{end.x + tang.x * hl, end.y + tang.y * hl};
    Vector2 b1{end.x + nrm.x * hw, end.y + nrm.y * hw};
    Vector2 b2{end.x - nrm.x * hw, end.y - nrm.y * hw};
    // Thick neck that joins the arc to the head.
    DrawLineEx(end, Vector2{end.x + tang.x * hl * 0.35f, end.y + tang.y * hl * 0.35f}, hw * 0.9f,
               Color{15, 18, 22, 230});
    DrawLineEx(end, Vector2{end.x + tang.x * hl * 0.35f, end.y + tang.y * hl * 0.35f}, hw * 0.55f,
               Color{255, 235, 0, 255});
    // White outer edge and dark inner outline make the head stand out on any background.
    float o = 5.0f;
    Vector2 tipO{end.x + tang.x * (hl + o), end.y + tang.y * (hl + o)};
    Vector2 b1O{end.x + nrm.x * (hw + o), end.y + nrm.y * (hw + o)};
    Vector2 b2O{end.x - nrm.x * (hw + o), end.y - nrm.y * (hw + o)};
    Vector2 tipW{end.x + tang.x * (hl + o + 3.0f), end.y + tang.y * (hl + o + 3.0f)};
    Vector2 b1W{end.x + nrm.x * (hw + o + 3.0f), end.y + nrm.y * (hw + o + 3.0f)};
    Vector2 b2W{end.x - nrm.x * (hw + o + 3.0f), end.y - nrm.y * (hw + o + 3.0f)};
    // Draw both windings, so the head shows with or without face culling.
    DrawTriangle(tipW, b1W, b2W, Color{255, 255, 230, 255});
    DrawTriangle(tipW, b2W, b1W, Color{255, 255, 230, 255});
    DrawTriangle(tipO, b1O, b2O, Color{15, 18, 22, 255});
    DrawTriangle(tipO, b2O, b1O, Color{15, 18, 22, 255});
    Color headCol = Color{255, 235, 0, 255};
    DrawTriangle(tip, b1, b2, headCol);
    DrawTriangle(tip, b2, b1, headCol);
    if (turns > 1) {
        const char* txt = turns >= 3 ? "x3" : "x2";
        float tw = MeasureTextEx(GetFontDefault(), txt, 18.0f, 1.0f).x;
        Vector2 tp{cx - tw * 0.5f, cy - 9.0f};
        DrawTextEx(GetFontDefault(), txt, tp, 18.0f, 1.0f, Color{15, 18, 22, 220});
        DrawTextEx(GetFontDefault(), txt, {tp.x - 1.0f, tp.y - 1.0f}, 18.0f, 1.0f, col);
    }
}

void GuiRenderer::drawWorld(const Game& g, const AnimState& anim, float camX, float camY, int W, int H) const {
    int x0 = (int)std::floor(camX / TILE), x1 = (int)std::floor((camX + W) / TILE);
    int y0 = (int)std::floor(camY / TILE), y1 = (int)std::floor((camY + H) / TILE);

    // Thin grey grid lines that match the arena grid (no grass background).
    for (int x = std::max(0, x0); x <= std::min(g.numPiecesX, x1 + 1); x++) {
        float sx = x * TILE - camX;
        float ya = std::max(0.0f, -camY);
        float yb = std::min((float)H, g.numPiecesY * TILE - camY);
        if (yb > ya) DrawLineEx({sx, ya}, {sx, yb}, 1.0f, Color{150, 155, 160, 80});
    }
    for (int y = std::max(0, y0); y <= std::min(g.numPiecesY, y1 + 1); y++) {
        float sy = y * TILE - camY;
        float xa = std::max(0.0f, -camX);
        float xb = std::min((float)W, g.numPiecesX * TILE - camX);
        if (xb > xa) DrawLineEx({xa, sy}, {xb, sy}, 1.0f, Color{150, 155, 160, 80});
    }

    // Stairs (2x2 area each). Yellow highlight when the player stands on them.
    if (g.land) {
        for (const Stair& s : g.land->stairs) {
            if (s.x + 1 < x0 || s.x > x1 || s.y + 1 < y0 || s.y > y1) continue;
            bool active = (&s == g.player.stairsHere);
            sprite("stairs", (s.x + 1) * TILE - camX, (s.y + 1) * TILE - camY, TILE * 2.0f, TILE * 2.0f, 0.0f,
                   active ? Color{255, 245, 150, 255} : WHITE);
            if (active) {
                DrawRectangleLinesEx({s.x * TILE - camX - 3.0f, s.y * TILE - camY - 3.0f, TILE * 2.0f + 6.0f,
                                      TILE * 2.0f + 6.0f},
                                     3.0f, Color{255, 220, 60, 220});
            }
        }
    }

    // Objective marker: a pulsing star on an empty cell.
    if (g.land && g.objMarkerActive && !g.objectiveDone) {
        int ox = g.land->objX, oy = g.land->objY;
        if (g.inArena(ox, oy) && !g.gameGrid[ox][oy]) {
            float pulse = 1.0f + 0.12f * std::sin((float)GetTime() * 5.0f);
            sprite("objective", (ox + 0.5f) * TILE - camX, (oy + 0.5f) * TILE - camY, TILE * pulse, TILE * pulse);
        }
    }

    // A block in an arm that is sliding out is drawn in the arm pass below, on top of the arena.
    auto isSlidingArmBlock = [&](const Block* b) {
        if (anim.arms.empty()) return false;
        for (const AnimState::Arm& arm : anim.arms) {
            if (arm.offset <= 0.001f) continue;
            for (const Block* ab : arm.blocks)
                if (ab == b) return true;
        }
        return false;
    };

    // Arena blocks (landscape, player, enemy, flying arms).
    int cx0 = std::max(0, x0), cx1 = std::min(g.numPiecesX - 1, x1);
    int cy0 = std::max(0, y0), cy1 = std::min(g.numPiecesY - 1, y1);
    for (int y = cy0; y <= cy1; y++) {
        for (int x = cx0; x <= cx1; x++) {
            const Block* b = g.gameGrid[x][y];
            if (!b) continue;
            float sx = x * TILE - camX, sy = y * TILE - camY;
            // Blinded: hide everything except the player's blocks and collectables.
            bool visible = b->owner == &g.player || b->collectable;
            if (g.player.blindTimer > 0 && !visible) {
                DrawRectangle((int)sx, (int)sy, (int)TILE, (int)TILE, Color{0, 0, 0, 150});
                continue;
            }
            if (b->type == "heart") {
                // Heart cell: draw the robot's face last, in this cell's draw order.
                auto heartAt = [&](const Robot& R) {
                    return R.gridSize > 0 && R.heart && R.myX + R.heartX == x && R.myY + R.heartY == y;
                };
                if (heartAt(g.player)) drawFace(g, anim, g.player, camX, camY);
                else if (g.enemyExists && !g.enemy.dead && heartAt(g.enemy)) drawFace(g, anim, g.enemy, camX, camY);
                continue;
            }
            if (isSlidingArmBlock(b)) continue;
            float bx = sx, by = sy, brot = 0.0f, bscale = 1.0f;
            bool bflipX = false, bflipY = false;
            float bsqX = 1.0f, bsqY = 1.0f;
            robotDrawOffset(g, anim, b->owner, bx, by);
            applyStair(anim, b->owner, camX, camY, bx, by, brot, bscale);
            applyClimb(g, anim, b->owner, camX, camY, bx, by, bflipX, bflipY, bsqX, bsqY);
            applyTurn(g, anim, b->owner, camX, camY, bx, by, brot);
            drawCell(b, bx, by, brot, bscale, bflipX, bflipY, bsqX, bsqY);
        }
    }

    // Motor and spring arms: draw the slid-out blocks on top of the arena.
    for (const AnimState::Arm& arm : anim.arms) {
        if (arm.offset <= 0.001f || !arm.owner) continue;
        const Robot& R = *arm.owner;
        if (&R != &g.player && !(g.enemyExists && &R == &g.enemy)) continue;
        float ox = 0.0f, oy = 0.0f;
        robotDrawOffset(g, anim, &R, ox, oy);
        for (size_t i = 0; i < arm.blocks.size(); i++) {
            const Block* b = arm.blocks[i];
            if (!b || b->destroyed) continue;
            int hx = arm.homeX[i], hy = arm.homeY[i];
            if (hx < 0 || hy < 0 || hx >= R.gridSize || hy >= R.gridSize || R.grid[hx][hy] != b) continue;
            if (g.player.blindTimer > 0 && b->owner == &g.enemy) continue; // hidden by a blinder
            float fx = (R.myX + hx + arm.dx * arm.offset) * TILE - camX + ox;
            float fy = (R.myY + hy + arm.dy * arm.offset) * TILE - camY + oy;
            float brot = 0.0f, bscale = 1.0f;
            applyStair(anim, &R, camX, camY, fx, fy, brot, bscale);
            applyTurn(g, anim, &R, camX, camY, fx, fy, brot);
            if (fx > W || fy > H || fx + TILE < 0 || fy + TILE < 0) continue;
            drawCell(b, fx, fy, brot, bscale);
        }
    }

    // Edit mode: cursor and a ghost of the block that would be placed.
    const Robot& P = g.player;
    if (P.isEditing) {
        int ex = P.myX + P.editCurX, ey = P.myY + P.editCurY;
        float sx = ex * TILE - camX, sy = ey * TILE - camY;
        robotDrawOffset(g, anim, &P, sx, sy);
        if (P.selectedType >= 0 && P.selectedType < (int)P.invTypes.size() &&
            g.isAddable(P, P.editCurX, P.editCurY)) {
            sprite(invSpriteId(P.invTypes[P.selectedType]), sx + TILE * 0.5f, sy + TILE * 0.5f, TILE, TILE,
                   0.0f, Color{255, 255, 255, 120});
        }
        DrawRectangleLinesEx({sx + 1.0f, sy + 1.0f, TILE - 2.0f, TILE - 2.0f}, 3.0f, Color{255, 230, 60, 235});
    }

    // Mouse guide: a highlighted grid line, a spin arrow in front of the player, or a small
    // spin arrow at a corner. A clicked guide is highlighted much more strongly.
    const AnimState::MouseGuide& mg = anim.mouse;
    Color guideCol = mg.locked ? Color{255, 255, 190, 255} : Color{255, 230, 70, 195};
    if (mg.kind == 1) {
        bool vert = mg.dirX != 0;
        float linePos = vert ? (mg.dirX > 0 ? mg.rightX : mg.leftX) : (mg.dirY > 0 ? mg.bottomY : mg.topY);
        if (mg.locked) {
            if (vert) DrawRectangle((int)(linePos - camX - 7.0f), 0, 14, H, Color{255, 235, 90, 110});
            else DrawRectangle(0, (int)(linePos - camY - 7.0f), W, 14, Color{255, 235, 90, 110});
        }
        float thick = mg.locked ? 9.0f : 3.5f;
        if (vert) DrawLineEx({linePos - camX, 0.0f}, {linePos - camX, (float)H}, thick, guideCol);
        else DrawLineEx({0.0f, linePos - camY}, {(float)W, linePos - camY}, thick, guideCol);
    } else if (mg.kind == 2) {
        // In front of the player, just outside the body.
        float dist = 0.35f * TILE;
        float cx = mg.px, cy = mg.py;
        if (mg.dirX > 0) cx = mg.rightX + dist;
        else if (mg.dirX < 0) cx = mg.leftX - dist;
        else if (mg.dirY > 0) cy = mg.bottomY + dist;
        else if (mg.dirY < 0) cy = mg.topY - dist;
        if (mg.locked) drawArcArrow(cx - camX, cy - camY, TILE * 0.75f, mg.spinDir, 150.0f, 12.0f,
                                    Color{255, 235, 90, 110}, 0);
        drawArcArrow(cx - camX, cy - camY, TILE * 0.75f, mg.spinDir, 150.0f, mg.locked ? 8.0f : 4.5f,
                     guideCol, mg.spinTurns);
    } else if (mg.kind == 3) {
        // Small arrow at the body corner.
        float cx = (mg.cornerX > 0 ? mg.rightX : mg.leftX) + mg.cornerX * 0.30f * TILE;
        float cy = (mg.cornerY > 0 ? mg.bottomY : mg.topY) + mg.cornerY * 0.30f * TILE;
        if (mg.locked) drawArcArrow(cx - camX, cy - camY, TILE * 0.50f, mg.spinDir, 150.0f, 10.0f,
                                    Color{255, 235, 90, 110}, 0);
        drawArcArrow(cx - camX, cy - camY, TILE * 0.50f, mg.spinDir, 150.0f, mg.locked ? 6.0f : 3.5f,
                     guideCol, mg.spinTurns);
    }
}

void GuiRenderer::drawHud(const Game& g, int W, int H) const {
    // ---- top line: message or pause state (left), arena label (right)
    if (g.paused) {
        label("PAUSED - press P to continue", 16.0f, 12.0f, 24.0f, Color{255, 220, 60, 255});
    } else {
        std::string msg = g.message.empty() ? g.defaultMessage() : g.message;
        label(msg.c_str(), 16.0f, 12.0f, 24.0f, colorOf(g.messageColor));
    }
    char right[96];
    std::snprintf(right, sizeof right, "Arena %lld  %.1fs", (long long)g.curSeed, g.gameTime);
    float rw = MeasureTextEx(GetFontDefault(), right, 20.0f, 1.0f).x;
    label(right, (float)W - rw - 16.0f, 16.0f, 20.0f, RAYWHITE);

    // ---- objective line
    std::string obj = "OBJECTIVE: " + g.objectiveText(g.currentObjective);
    char buf[80];
    if (g.objectiveDone) {
        std::snprintf(buf, sizeof buf, "  [DONE %.1fs]", g.objectiveDoneTime);
        obj += buf;
    } else if (g.currentObjective == "killEnemy") {
        std::snprintf(buf, sizeof buf, "  [%d blocks left]", (int)g.enemy.totalNumBlocks);
        obj += buf;
    } else {
        std::snprintf(buf, sizeof buf, "  [%.1fs - touch the star]", g.gameTime - g.objectiveStart);
        obj += buf;
    }
    label(obj.c_str(), 16.0f, 46.0f, 20.0f, Color{255, 215, 70, 255});

    // ---- test mode: show the letters, and that the enemy is frozen
    if (g.testMode) {
        label("TEST MODE (enemy frozen)  M motor | J spring | B blinder | R scrambler | L ladder | K crystal | C collectables | T exit",
              16.0f, 74.0f, 18.0f, Color{120, 230, 230, 255});
    }

    // ---- bottom panel: inventory, status, control hints
    const int n = (int)g.player.invTypes.size();
    const float icon = 36.0f, slotW = 62.0f;
    int perRow = std::max(1, (int)((W - 40.0f) / slotW));
    int rows = std::max(1, (n + perRow - 1) / perRow);
    float panelH = 10.0f + rows * 46.0f + 2.0f + 24.0f + 40.0f + 10.0f;
    float py = (float)H - panelH;
    DrawRectangle(0, (int)py, W, (int)panelH, Color{0, 0, 0, 168});
    DrawRectangle(0, (int)py, W, 2, Color{255, 255, 255, 60});

    float ix0 = 20.0f, iy0 = py + 10.0f;
    if (n == 0) {
        label("BLOCKS: (none collected yet)", ix0, iy0 + 8.0f, 20.0f, Color{175, 175, 175, 255});
    } else {
        for (int i = 0; i < n; i++) {
            int col = i % perRow, row = i / perRow;
            float ix = ix0 + col * slotW, iy = iy0 + row * 46.0f;
            sprite(invSpriteId(g.player.invTypes[i]), ix + 20.0f, iy + icon * 0.5f, icon, icon);
            bool sel = (i == g.player.selectedType);
            if (sel) DrawRectangleLinesEx({ix, iy - 2.0f, 40.0f, 40.0f}, 3.0f, Color{255, 230, 60, 255});
            char key[4], cnt[16];
            std::snprintf(key, sizeof key, "%d", i < 9 ? i + 1 : 0);
            int q = i < (int)g.player.invQuants.size() ? g.player.invQuants[i] : 0;
            std::snprintf(cnt, sizeof cnt, "x%d", q);
            label(key, ix + 1.0f, iy + 1.0f, 16.0f, Color{235, 235, 235, 230});
            label(cnt, ix + 15.0f, iy + 29.0f, 16.0f, Color{255, 245, 150, 255});
        }
    }

    float y2 = iy0 + rows * 46.0f + 2.0f;
    std::string enemyStr;
    if (g.noEnemyMode) {
        enemyStr = "off";
    } else if (g.enemyExists && g.enemy.alive && !g.enemy.dead) {
        if (g.enemy.isThief) enemyStr = "THIEF " + std::to_string(g.enemy.totalNumBlocks) + " blk";
        else enemyStr = std::to_string(g.enemy.totalNumBlocks) + " blk";
    } else {
        enemyStr = "respawning";
    }
    std::string status = "Speed x" + std::to_string(g.player.fastSpeed_fixed) + " | Enemy: " + enemyStr;
    if (g.player.blindTimer > 0) status += " | BLIND " + std::to_string(g.player.blindTimer / 6) + "s";
    if (g.player.scrambleTimer > 0) status += " | SCRAMBLED " + std::to_string(g.player.scrambleTimer / 6) + "s";
    label(status.c_str(), 20.0f, y2, 20.0f, RAYWHITE);

    float y3 = y2 + 24.0f;
    label("WASD move | Q/E turn | Mouse hover/click | N new world | Space edit | Enter stairs/place | P pause",
          20.0f, y3, 16.0f, Color{220, 220, 220, 235});
    label("1-9,0 pick block | Tab next motor | F fire | X delete | H or F1 help | F11 fullscreen", 20.0f,
          y3 + 18.0f, 16.0f, Color{220, 220, 220, 235});

    // ---- help panel
    if (g.showHelp) {
        static const char* lines[] = {
            "HELP  -  press H or Esc to close",
            "",
            "  WASD / arrows   move the robot (edit mode: cursor)",
            "  Q / E           turn the robot left / right",
            "  Mouse           hover a side to highlight a move line, then click",
            "                  hover in front / a corner for a spin arrow, then click",
            "  N               restart in a new random world",
            "  Space           stop and toggle edit mode",
            "  Enter           take the stairs (edit mode: place block)",
            "  X               delete the block under the cursor",
            "  1-9, 0          choose an inventory block",
            "  Tab             choose the next motor or spring",
            "  F               fire the chosen motor or spring",
            "  T               test mode on/off (enemy frozen while on)",
            "  M / J / B / R / L / K   test mode: new shape with motor /",
            "                  spring / blinder / scrambler / ladder / crystal",
            "  C               test mode: add a few collectables",
            "  P               pause",
            "  H or F1         show or hide this help",
            "  F11             fullscreen",
            "",
            "Goal: destroy the enemy heart, or touch the star.",
            "A ladder (H) lets you cross a wall: stand next to",
            "stone with a ladder pointing at it, then move into",
            "the wall. If the wall is at the arena edge, you",
            "climb into the next world. Blue squares are stairs:",
            "stand on them and press Enter.",
        };
        const int nl = (int)(sizeof(lines) / sizeof(lines[0]));
        float boxW = std::min((float)W - 60.0f, 860.0f);
        float boxH = nl * 26.0f + 40.0f;
        float bx = (W - boxW) * 0.5f, by = std::max(10.0f, (H - boxH) * 0.5f - 40.0f);
        DrawRectangleRec({bx, by, boxW, boxH}, Color{10, 14, 10, 238});
        DrawRectangleLinesEx({bx, by, boxW, boxH}, 2.0f, Color{120, 220, 220, 255});
        for (int i = 0; i < nl; i++)
            label(lines[i], bx + 24.0f, by + 18.0f + i * 26.0f, 20.0f,
                  i == 0 ? Color{120, 230, 230, 255} : RAYWHITE);
    }
}

void drawnHeartCenter(const Game& g, const AnimState& anim, const Robot& R, float& outX, float& outY) {
    StairPose sp = stairPose(anim, &R);
    if (sp.active) {
        outX = sp.cx;
        outY = sp.cy;
        return;
    }
    ClimbPose cp = climbPose(g, anim, &R);
    if (cp.active) {
        outX = cp.cx;
        outY = cp.cy;
        return;
    }
    RobotPose pose = robotPose(g, anim, &R);
    float ox = 0.0f, oy = 0.0f;
    robotDrawOffset(g, anim, &R, ox, oy);
    outX = pose.pivotX + pose.shiftX + ox;
    outY = pose.pivotY + pose.shiftY + oy;
}

void GuiRenderer::draw(const Game& g, const AnimState& anim, float camX, float camY, int W, int H) {
    drawWorld(g, anim, camX, camY, W, H);
    drawHud(g, W, H);
}

} // namespace fr
