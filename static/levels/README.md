# Levelset Structure

**Layout and structure of the levelset level containing files.**

## Levelset contents

A levelset is made up of:
+ a levelset descriptor in INI format, outlining all relevant settings regarding each of the levels, their order and their rules
+ each level's tiles serialized into Zstandard compressed binary data in separate files, for the `LEVEL_DATA` key to point to in each level section

The levelset files, descriptor and levels, are placed into a folder to hold the levelset data together. If distributed as a `.zip`, it should be extracted and placed as a folder in the location levelsets are held.

A levelset descriptor is structured as follows:
+ `[Set.Overview]`, an overview section containing settings shared by all levels 
+ `[Set.Levels.#]`, a section for each level settings, where `#` matches the `LEVEL_ID` integer

## Example levelset

### `LevelSet123/levelset.ini`

```ini
[Set.Overview]
LEVELSET_FORMAT = 0
LEVELSET_FORMAT_REV = 0
LEVELSET_RULESET = sokoban
LEVELSET_NAME = Test Levelset
LEVELSET_AUTHOR = Test Author
LEVELSET_DESCRIPTION = A test levelset for development purposes.
LEVELSET_COUNT = 2

[Set.Levels.0]
LEVEL_ID = 0
LEVEL_NAME = Test Level 1
LEVEL_DESCRIPTION = This is the first test level.
LEVEL_HINT = Try pushing the crate onto the target.
LEVEL_VALID = true
LEVEL_COMPLETE_TYPE = gem
LEVEL_COMPLETE_TIMEOUT_S = 0
LEVEL_WIDTH = 10
LEVEL_HEIGHT = 10
LEVEL_PLAYER_X = 1
LEVEL_PLAYER_Y = 1
LEVEL_DATA = level1.bin

[Set.Levels.1]
LEVEL_ID = 1
LEVEL_NAME = Test Level 2
LEVEL_DESCRIPTION = This is the second test level.
LEVEL_HINT = Another test string.
LEVEL_VALID = false
LEVEL_COMPLETE_TYPE = box
LEVEL_COMPLETE_TIMEOUT_S = 90
LEVEL_WIDTH = 10
LEVEL_HEIGHT = 10
LEVEL_PLAYER_X = 1
LEVEL_PLAYER_Y = 1
LEVEL_DATA = level2.bin
```
## Playing a levelset

The starter set in `first_steps/` is a working example. Put a directory with
`levelset.ini` and its data files under `static/levels/` and run `./build.sh`
from the project root. For a running build, add the directory under
`build/levels/` instead. New Game rescans the installation each time.
The example above illustrates the format. Its gem and disabled entries are
unavailable in this build.

Use format 0, revision 0, ruleset `sokoban` and consecutive IDs starting at
zero. Set `LEVEL_VALID = true` and `LEVEL_COMPLETE_TYPE = box` to enable play.
A timeout of zero gives unlimited time. A positive value counts down in
seconds. The level description appears in the picker and the hint appears
when pressing H.

Save the board with `WorldSerializer::save` using the same build architecture
as the game. The binary stores native dimensions and cereal tile stacks,
a checksum and Zstandard compression. The area may contain at most 1,048,576
cells. The width and height must agree with the descriptor. Leave the player
out of the binary. The zero-based spawn must be empty or walkable.

### Tiles and gates

Use graphics atlas 0. Within each range below, the order is red, green,
blue, yellow, then plain.

| Tile IDs | Meaning |
| --- | --- |
| 35–39 | Movable crates |
| 40–44 | Target shadows |
| 45–49 | Raised metal gates |
| 50–54 | Lowered metal gates |

A crate already on a shadow uses two tiers with the shadow first. Every
shadow must hold a crate of its own color to finish. All matching gates
lower together when every shadow of their color is filled correctly.
If a match is broken, each occupied gate waits until clear before rising.
Gates without a corresponding shadow retain their initial state.

## Editor saves

**Level Editor** writes an INI descriptor and compressed boards into a new
`custom_N` directory in the same library used by **New Game**. The first
save of an imported set creates a separate copy. Keep the hidden
`.sokobox-editor` marker with a set to edit it in place. To distribute a
copy, include the descriptor and the files named by its `LEVEL_DATA`
entries. The marker is optional for playing.

Saving alternates between two groups of board files. The editor reads each
new binary back with `WorldSerializer::load` before replacing the descriptor.
The previous descriptor remains usable if a board fails to save.
