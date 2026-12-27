CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

SRC := src/main.cpp src/render.cpp src/game_core.cpp src/game_combat.cpp src/landscape.cpp
OBJ := $(SRC:.cpp=.o)
HDR := $(wildcard src/*.hpp)
BIN := facerobots

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ)

$(OBJ): $(HDR)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(BIN)

.PHONY: all clean
