# Adjourn

One position. One move.

Adjourn is a UCI chess engine and terminal analysis tool based on [Stockfish](https://github.com/official-stockfish/Stockfish).

## Fair Play Notice

Adjourn is **not** for use in games against people who do not know about it. Only use it for analysis, engine-vs-engine testing, or with explicit mutual agreement.

## Install & Build

```sh
git clone <repo-url>
cd Stockfish
./run.sh
```

`run.sh` builds the Stockfish/Adjourn engine binary in `src/` with `profile-build` and best native `ARCH` if not already built, builds `cli/adjourn-cli`, and starts the terminal interface.

### Commands

- `./run.sh`: build if needed and start the terminal analyzer.
- `./run.sh bench`: run engine benchmark and print `ARCH`, NNUE file, signature, and `Nodes/s`.
- `./run.sh rebuild`: clean and rebuild both `src/stockfish` (`profile-build`) and `cli/adjourn-cli`.
- `./run.sh syzygy`: download 5-piece Syzygy tablebases (`3-4-5` WDL and DTZ) into `syzygy/`.

## Termux (Android ARM64)

```sh
pkg update && pkg upgrade -y
pkg install -y git make clang llvm curl
git clone <repo-url>
cd Stockfish
./run.sh
```

`llvm` provides `llvm-profdata` for `profile-build`. If `llvm-profdata` is absent, `run.sh` falls back to `make build`.

## Usage

On startup, `adjourn-cli` asks for:
- Total RAM limit (`256 MB`, `512 MB` default, or `1 GB`): measures the base memory usage of the engine process and sets `Hash` so total memory usage stays under the selected limit.
- Thinking time: `3s`, `10s`, `30s`, or `until Enter`.

In the analysis loop, enter a FEN position to see the best move (`<from> to <to>` and standard algebraic notation), search depth, and evaluation.

### Optional Syzygy 5-Piece Tablebases

Run `./run.sh syzygy` to download 5-piece tablebases into `syzygy/` (or set `ADJOURN_SYZYGY_PATH` to an existing directory). When valid tablebases are present, `adjourn-cli` configures `SyzygyPath` and `SyzygyProbeLimit = 5` while keeping total engine + CLI RSS under the selected RAM limit.

## License

Adjourn is free software distributed under the GNU General Public License version 3. See [Copying.txt](Copying.txt) and [AUTHORS](AUTHORS).
