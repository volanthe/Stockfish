# Kairos (`kairos-chess`)

Kairos is a UCI chess engine and terminal analysis tool based on [Stockfish](https://github.com/official-stockfish/Stockfish).

## Fair Play Notice

Kairos is **not** for use in games against people who do not know about it. Only use it for analysis, engine-vs-engine testing, or with explicit mutual agreement.

## Build and Run

```sh
./run.sh
```

`run.sh` builds the Stockfish/Kairos engine binary in `src/` if not already built, builds the terminal interface in `cli/`, and starts the CLI.

Supported targets: Linux (x86_64, ARM64) and Termux on Android ARM64.

## Terminal Interface

On startup, `kairos-cli` asks for:
- Total RAM limit (`256 MB`, `512 MB` default, or `1 GB`): measures the base memory usage of the engine process and sets `Hash` so total memory usage stays under the selected limit.
- Thinking time: `3s`, `10s`, `30s`, or `until Enter`.

In the analysis loop, enter a FEN position to see the best move (`<from> to <to>` and standard algebraic notation), search depth, and evaluation.

## License

Kairos is free software distributed under the GNU General Public License version 3. See [Copying.txt](Copying.txt) and [AUTHORS](AUTHORS).
