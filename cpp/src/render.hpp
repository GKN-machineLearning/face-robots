// Terminal rendering (ANSI colours) and raw keyboard input.
#pragma once
#include "game.hpp"
#include <string>
#include <vector>

namespace fr {

enum Key {
    KEY_TIMEOUT = -3,
    KEY_EOF = -2,
    KEY_UP = 1000,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_ENTER = 13,
    KEY_ESC = 27,
    KEY_TAB = 9,
    KEY_CTRL_C = 3,
};

std::string renderFrame(const Game& g, int termCols, int termRows);

class Terminal {
public:
    bool init();
    void shutdown();
    void getSize(int& cols, int& rows) const;
    int readKey(int timeoutMs);

private:
    bool raw = false;
    bool altScreen = false;
    std::vector<unsigned char> buf;
};

} // namespace fr
