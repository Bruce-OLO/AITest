# Snake (C++ terminal game)

A small single-player snake game for Linux/POSIX terminals, written in C++17
with no third-party dependencies (no curses, no network, no database, no
persistent files).

## Requirements

- Linux/POSIX terminal supporting common ANSI/VT100 sequences (alternate
  screen, cursor hide/show, clear line).
- A terminal of at least 80 columns x 24 rows. The game uses a fixed 20 x 15
  board.
- C++17 compiler (`g++` 12+ tested) and GNU `make`.
- Python 3 is optional and only used for the optional PTY smoke test.

## Build, test, clean

Run from the repository root:

```sh
make            # builds build/snake
make test       # builds and runs rule/input/render/scheduler + CLI tests (no TTY needed)
make test-pty   # optional: Python 3 standard-library PTY smoke test
make clean      # removes build/
```

`make test` does not require a TTY, network access or Python.

## Run

```sh
./build/snake
./build/snake --seed 1     # fixed seed reproduces the same food sequence
./build/snake --help       # usage, controls, board and tick defaults
```

`--seed <n>` accepts an unsigned decimal 64-bit integer (including `0`). It
only fixes the random stream used for food placement; the initial snake,
movement rules and tick interval are unchanged.

Exit codes:

| Code | Meaning |
| --- | --- |
| 0 | Normal quit with `Q`, or `--help` |
| 1 | Not a TTY, terminal smaller than 80x24, I/O error or stdin EOF |
| 2 | Invalid command line arguments |
| 130 | Interrupted by `SIGINT` / `Ctrl+C` |
| 143 | Terminated by `SIGTERM` |

## Controls

| Key | Action |
| --- | --- |
| `Enter` / `Space` | Start from Ready state |
| `W` / `A` / `S` / `D` or arrow keys | Turn up / left / down / right |
| `P` | Pause while running, resume while paused |
| `R` | Restart after game over or win (returns to Ready) |
| `Q` | Quit from any state |
| `Ctrl+C` | Quit with cleanup (non-zero exit code) |

## Rules

- Board: 20 columns x 15 rows. The snake starts with length 3 at row 8,
  columns 10-12, heading right, in the Ready state. Nothing moves until
  `Enter` or `Space` is pressed.
- Every 150 ms the snake advances one cell. The tail moves too, except on a
  food tick where the snake grows by one cell and does not remove its tail.
- Turning: 180-degree reversal is ignored. At most one legal turn is applied
  per tick; additional turn keys in the same tick interval are ignored and are
  not queued. Direction keys are ignored in Ready, Paused, Lost and Won states.
- Food: eating gives +10 points, grows the snake by 1 and immediately spawns a
  new food in a uniformly selected empty cell. With the default board the
  maximum score is 2970 (297 foods over the initial length of 3).
- Collision: moving outside the board loses. Moving into the current tail
  cell is allowed only when the snake is not growing that tick (the tail moves
  away); moving into any other snake segment loses.
- Win: eating the last free cell so the snake fills all 300 cells enters Won.
  Lost and Won both stop movement/scoring, show the final score, and accept
  `R` (restart) or `Q` (quit).
- Pause: freezes movement, scoring, food and the tick timer. Resume starts a
  fresh full 150 ms interval; missed time is not caught up.

## UI

Pure ASCII: head `@`, body `o`, food `*`, border `+`/`-`/`|`, empty cells are
spaces. The fixed 80x24 layout shows a HUD line (score, state, length), the
closed board, controls, a legend and a state message. Frames are redrawn in
full with ANSI cursor positioning and erase-to-end-of-line, so no stale cells
remain. No color is required.

If the terminal is smaller than 80x24 at startup, the game prints a clear
error and exits non-zero without changing terminal modes. If it becomes too
small while running, an overlay is shown, the tick is frozen and pending turns
are dropped; resizing back redraws and resumes cleanly. `Q` always exits.

## Known limitations

- Linux/POSIX terminals with ANSI/VT100 support are the target; Windows and
  macOS are not part of the acceptance scope.
- Board size, tick interval and score per food are fixed by design (no
  in-game configuration or command-line flags for them).
- `SIGKILL` cannot be caught, so the terminal cannot be restored after it.
- No high-score persistence, save files, logging, audio, levels, obstacles,
  colors or AI.
- The PTY smoke test relies on wall-clock timing and may be sensitive to a
  heavily loaded machine; core rules are covered by deterministic unit tests
  that do not sleep.
