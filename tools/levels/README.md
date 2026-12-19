# Sketching gem puzzles

Run these commands from the repository root with Python 3.10 or later.
The first command checks the sketch. The second samples up to twelve
single-tile changes and prints each layout that beats the previous push count.

```sh
python3 tools/levels/hunt.py tests/fixtures/levels/lockpicking.txt
python3 tools/levels/hunt.py tests/fixtures/levels/lockpicking.txt --trials 12 --seed 23
```

Add `--route` to print WASD solutions. Uppercase letters push crates.
Use `--budget 500000` to raise the default limit of 200,000 search states
per layout. A larger budget can require considerable memory.

## Drawing a map

Copy the text file and edit the grid. Enclose it in walls and use exactly
one player. Include one crate and one shadow for each color you use.

| Tile | Symbol |
| --- | --- |
| Wall, floor, player | `#`, `.`, `@` |
| Red, green, blue, yellow crates | `R G B Y` |
| Matching shadows | `r g b y` |
| Initially raised gates, same order | `0 1 2 3` |
| Initially lowered gates, same order | `4 5 6 7` |
| Coin, blue gem, green gem, star | `$`, `!`, `%`, `*` |

The sketch represents collisions and circuits. Use the level editor to
recreate a candidate, choose wall sprites and save the playable board.
The script only reads text and writes to standard output. It does not
modify game files. Stacked items, plain crates, multiple crates of one
color, timers and box objectives are outside this format.

## Interpreting results

The search groups player positions connected by walking and considers
one crate push at a time. It collects reachable pickups before moving a
crate because they block pushes until collected. A gate that closes under
a player or crate can be vacated. Variations move a single crate or shadow
to an adjacent empty tile while keeping all gates and pickups in place.

Push count is a rough way to compare layouts. The search skips pushes
that make a crate unable to return to its shadow even with every gate open.
A gem puzzle can still be solvable by abandoning a crate. A failed search
therefore does not prove a deadlock, and a route can include extra walking.
Playtest the chosen design in the engine.
