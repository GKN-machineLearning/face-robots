// Desktop drawing with raylib: the arena, the robots with the original sprites, and the HUD.
#pragma once
#include "game.hpp"
#include <raylib.h>
#include <map>
#include <string>

namespace fr {

// Pixels per arena cell. 40 matches the browser game at its default zoom (32 cells across a 1280 px screen).
constexpr float TILE = 40.0f;

struct GuiRenderer {
    std::map<std::string, Texture2D> tex;

    // Load every sprite from imagesDir (the repo's images/ folder, with a trailing slash).
    bool load(const std::string& imagesDir);
    void unload();

    const Texture2D* get(const std::string& id) const;

    // Draw the world and the HUD for one frame. camX/camY are the world pixel at the screen's top-left corner.
    void draw(const Game& g, float camX, float camY, int screenW, int screenH);

private:
    void drawWorld(const Game& g, float camX, float camY, int screenW, int screenH) const;
    void drawCell(const Block* b, float sx, float sy) const;
    void drawFaces(const Game& g, float camX, float camY) const;
    void drawHud(const Game& g, int screenW, int screenH) const;

    // Draw texture "id" centered at (cx, cy), scaled to w x h pixels, rotated clockwise by rotation degrees.
    void sprite(const std::string& id, float cx, float cy, float w, float h, float rotation = 0.0f,
                Color tint = WHITE) const;
    // Text with a black shadow, so it stays readable over the grass.
    static void label(const char* text, float x, float y, float size, Color color);
};

} // namespace fr
