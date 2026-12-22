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

## Desktop music

Open **Sequencer** in the editor and choose **New track**. Press **Play** to
preview the expression, or edit `t` while stopped or paused to start at a
specific sample. **Apply** keeps the tracks in the editor. Choose a track
in **Settings → Music track** for each level, apply, then **Save** the set.

Orange tracks come from `[Set.Tracks.#]` sections in `sokobox.ini`. They
are read-only in the Sequencer. Pick one directly in Settings to use
`LEVEL_TRACK=default:0` for default track 0, or duplicate it to embed an
editable copy and its credits in the levelset. A reference needs the same
default track on the receiving installation. Author and description are optional.

Each optional `[Set.Tracks.#]` section defines one mono track. Use its number
as `LEVEL_TRACK` in any level section. Omit that key for silence.

```ini
[Set.Tracks.7]
TRACK_NAME = Staircase
TRACK_AUTHOR = Example composer
TRACK_DESCRIPTION = Four rising notes
TRACK_MODE = float
TRACK_SAMPLE_RATE = 16000
TRACK_VOLUME = 20
TRACK_EXPRESSION = notes=[0,3,7,10], n=notes[(t>>12)&3], sin(2*PI*220*pow(2,n/12)*t/rate)
```

- `rate` is the sample rate in Hz (1–48000). `t` starts at zero and advances
  once per sample. Volume is a percentage from 0 to 100.
- `unsigned` and `signed` floor and wrap to eight bits. Their respective
  midpoints are 128 and 0. `float` clamps to the range −1 to 1.
- Expressions support arithmetic, remainder, comparisons, `?:`, bitwise
  operators including `>>>`, `**`, `PI`, `sin`, `cos`, `tan`, `asin`, `acos`,
  `atan`, `atan2`, `abs`, `floor`, `min`, `max` and `pow`. Use plain ASCII note
  strings such as `"ACDE".charCodeAt(t>>12&3)` without escape sequences.
  Define variables and constant arrays with comma-separated
  assignments before the final expression. The editor saves line breaks
  as literal `\n` in the INI file.
- Variables start at zero and persist between samples. Assignments such as
  `l+=r+=0.01` update them. Each sample starts with a fresh `t`, so
  `t/=rate` converts it to seconds for that sample. Only the selected branch
  of `?:` runs. Seeking or recompiling clears variable history. Use Restart
  for exact playback of tracks with feedback.
- Playback continues until the level changes or you leave play. Use
  `t % 32000` in place of `t` for a 32000-sample repeating phrase.

## Level goals

Each level has its own `LEVEL_COMPLETE_TYPE`. Choose **Boxes** or **Gems** in
the editor's level settings. A set can contain both types.

- `box` requires a matching crate on every shadow.
- `gem` requires the player to pick up every coin, blue gem, green gem and
  star. Pickups block crates until collected.
  Shadows still control gates, but have no bearing on the score.

Shift-click a pickup onto a bare box shadow to place both at ground level.
The player can collect the pickup, leaving the shadow ready for a crate.
This works with either goal type.

The four pickups use rows 0, 6, 7 and 8 of `a_items` respectively. The board
stores atlas 1, the first sprite of the row (0, 48, 56 or 64) and eight frames.

## Inventory items

The green **Nitro Potion** uses row 10 of `a_items` (atlas 1, sprite 80, eight
frames). Place it on empty ground or a bare shadow. It blocks crates and
goes into the player's inventory on contact. It never counts toward a gem goal.

Using Nitro clears blocks, crates and gates in the eight neighboring cells,
including any tiles underneath them. Loose pickups and bare shadows survive.
Destroyed shadows stop counting toward the box goal and gate requirements.
Undo restores the entire blast and the potion together.

## Metal gates

Place a raised gate to block a passage or a lowered gate to leave it open.
When every shadow of a color holds a matching crate, each gate of that color
switches to the opposite of its placed state. This also applies to crates
already on shadows at level start. Breaking the match restores the placed
states. A gate waits to close until the player or crate on it moves away.
Gates with no shadows of their color stay as placed.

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
LEVEL_HINT = Walk over the coin to collect it.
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