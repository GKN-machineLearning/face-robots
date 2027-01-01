# Face Robots - C++ terminal version

A C++17 port of the browser game "Face Robots" in this repository
(`game.js`, `robots/`, `blocks/`, `landscape.js`, `enemyFactory.js`, `objectives.js`).
It runs in a terminal with ANSI colours and has no third-party dependencies.

## Build and run

```
cd cpp
make -j4
./facerobots --seed 42
```

The terminal needs at least 44 columns and 14 rows. The game uses the alternate
screen and restores the terminal when you quit with `Ctrl+C`. On a narrow
terminal the game shows shorter hints, wraps the block list onto two lines and
cuts long text with `…`; press `?` for the full help.

## Controls

| Key | Action |
| --- | --- |
| `W A S D` / arrow keys | Move the robot (in edit mode: move the cursor) |
| `Q` / `E` | Turn the robot anticlockwise / clockwise |
| `Space` | Stop and toggle edit mode |
| `Enter` | Take the stairs / place the selected block (edit mode) |
| `X` | Delete the block under the cursor (edit mode) |
| `1`-`9`, `0` | Select an inventory block (edit mode) |
| `Tab` | Select the next motor or spring |
| `F` | Fire the selected motor or spring |
| `P` | Pause |
| `?` or `H` | Show or hide the help panel (`Esc` closes it) |
| `Ctrl+C` | Quit |

The player starts with 10 blocks (heart, 8 walls, 1 knife) and 3 of each
inventory block (wall, knife, motor, spring, ladder, fan), as in the JS debug
setup. Destroyed blocks fly away as collectables; move the heart over one to
attach it to the robot. In edit mode, deleted blocks go back to the inventory.

The screen shows the arena, the objective line, the message line, the block
inventory and the controls. Player blocks are cyan, the enemy is red, a thief
robot is yellow, landscape stone is white/grey, stairs are blue `≡` (yellow when
you stand on them) and the objective star is yellow `★`. Ladders are drawn on
top of the arena as `H` (magenta for the player, yellow for an enemy).

## Options

| Option | Meaning |
| --- | --- |
| `--seed N` | Start in world N (default: from the clock) |
| `--no-enemy` | Do not spawn enemies |
| `--difficulty D` | Enemy difficulty 0..1 (default 0). Higher values make the enemy ignore being blocked more often |
| `--script KEYS` | Run a key script, one tick per key, print a summary and exit. `|` = one tick without a key, `:` = 10 ticks without a key |
| `--auto N` | A simple bot plays N ticks, then prints a summary and exits |
| `--selftest N` | Generate N landscapes and check their size, floor, stairs, spawns and enemy grid |
| `--frame` | With `--script` or `--auto`: print the final frame (useful for tests) |

## What is ported

- Same seeded random generator (`seed = (seed * 9301 + 49297) % 233280`) and the
  same enemy body generators (`designEnemy` and `designEnemyMotor` from
  `enemyFactory.js`).
- Landscape generation: compact arenas and a simplified tubular arena variant,
  noise, stairs, spawn sites, enemy spawn points and objective selection.
- Block stats from `blockConfig.js` (wall, knife, heart, motor, spring, fan,
  ladder, crystal, blinder, scrambler, chain, obstacle) and the combat rules:
  knife forward strength 2, side strength 1, resistance 9, wall resistance 3,
  special 9, very special 12, uber special 15. Partial damage makes the
  attacker bounce back but keeps the damage; a destroyed block lets the robot
  advance.
- Robot movement, speed (fans, `MAX_SPEED = 16`), rotation with overlap
  extraction, grid shrinking, gap-filling in edit mode, connected-to-heart check,
  ladder climbing over walls.
- Collectables flying away when a block is destroyed, and picking them up.
- Motors and springs. A motor slides its arm and itself along the body, in the
  direction the arm's knives point, one cell per base block on the runway (as
  in `Motor.getDir` and `moveAll` in `motor.js`), then back. Spring weapons
  shoot out in the pointing direction.
- The enemy AI (chase, rotate a knife toward the travel direction, strafe when
  blocked, wander when blinded), blinder/scrambler effects. A motor enemy
  fires a motor when the player lines up in front of an arm, with a 12-tick
  cooldown.
- The motor-style enemy factory (`designEnemyMotor` / `designMotor` from
  `enemyFactory.js`): arenas that are not the first one get a motor enemy with
  probability 0.7. These enemies carry motors and fire them at the player.
- The thief robot (`thief.js`): after a real enemy is destroyed there is a
  chance of `specialCollectables * 0.4` (1% .. 90%) that a thief appears
  instead of the next enemy. The thief takes the nearest collectable (it
  prefers special blocks and knives), steals it, and runs for the arena edge
  when nothing is left or when it cannot get closer to a target. If it reaches
  the edge it gets away; if you destroy it you get a "Thiefbot destroyed!"
  message. A normal enemy comes back after the thief is gone.
- Ladder climbing: when a ladder points at wall stone and there is room for the
  robot on the other side, the robot flips over the wall. The ladder stays on
  the last wall cell and does not collide with landscape stone.
- Stairs and portals, world edges, arena transitions, enemy kill, respawn,
  player death and restart.
- Objectives: demolish the enemy, touch the star, and the event objectives.

## Simplifications and missing parts

- No multiplayer, PVP, sockets, chat or rival robots.
- No handy-thief robots, and the `killThief` objective has no completion check
  (the JS game has no handler for it either; you can still destroy a thief).
- Enemy motor firing uses only the motor's own row/column and a simple
  distance roll; the JS game also checks the arm's weapon cell and animates
  the motor over several turns.
- The thief AI is greedy: it walks straight at its target, sidesteps once when
  blocked, and has no path finding. The JS thief enters through a hole in the
  arena wall; here it appears just inside the arena edge, and it leaves when it
  reaches the edge instead of digging its way out. It does not turn its body.
- No climber enemy; ladder climbing is a single flip and does not use the JS
  `climbX`/`climbY` bookkeeping.
- The tubular arena generator is simplified.
- No fabric.js images or animations; the enemy does not fade in, and real-time
  animation timers are replaced by fixed ticks (`0.16 s` per tick, 6 ticks per
  second).
- Motor/spring arms return to their start position after the shot.
- Magic blocks (blinder, scrambler) use fixed timer lengths.
- Enemy AI is a much smaller version of `enemy.js` (no look-ahead prediction).
- The enemy does not move while the player is in edit mode.

## Files

| File | Contents |
| --- | --- |
| `src/main.cpp` | Entry point, options, key mapping, real-time loop, bot and self-test |
| `src/game.hpp`, `src/game_core.cpp`, `src/game_combat.cpp` | Game state, flow, robots, edit mode, objectives, combat, specials, enemy AI |
| `src/landscape.hpp`, `src/landscape.cpp` | Enemy design and arena generation |
| `src/render.hpp`, `src/render.cpp` | ANSI frame renderer and raw terminal input |
| `src/block.hpp`, `src/robot.hpp`, `src/rng.hpp` | Data structures and the seeded RNG |
