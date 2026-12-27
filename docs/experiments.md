# Adjourn Strength Experiments

## Environment & Constraints

- **Base revision**: `2ff5946d54275183b5b32224ff5ecad22d325ebd` (`master`)
- **Required network**: `nn-36f9fbc7c134.nnue` (`Network::Version = 0x6a448afa`, `Network::hash = 0x9a4fcb66`)
- **Local sandbox**: Intel Xeon @ 2.60 GHz (1 physical core / 2 logical threads), 3939 MB RAM; outbound network restricted to `github.com`, `codeload.github.com`, `api.github.com`, `registry.npmjs.org`, `pypi.org`, `files.pythonhosted.org`.
- **GitHub Actions CI**: `ubuntu-latest` (x86_64) and `ubuntu-24.04-arm` (ARM64), where `nn-36f9fbc7c134.nnue` and `official-stockfish/books` (`UHO_4060_v4.epd`) are reachable.

## Official NNUE Network Verification (Local Sandbox vs CI)

- **Local sandbox**: `tests.stockfishchess.org` and `media.githubusercontent.com` (Git LFS) are blocked by the sandbox egress allowlist; `registry.npmjs.org/stockfish@19.0.2` embeds `nn-1a298aa575a0.nnue` (`Network::hash = 0xa85b2205` != `0x9a4fcb66`). Therefore no strength match was executed inside the local sandbox.
- **GitHub Actions CI**: `make -C src net` downloads `nn-36f9fbc7c134.nnue` and verifies its SHA-256 prefix matches `36f9fbc7c134` on both `x86_64` and `ARM64`.

## Fastchess & SPRT Setup

- **Match driver**: `Disservin/fastchess` (`8946160`)
- **Opening book**: `official-stockfish/books` `UHO_4060_v4.epd` (`-repeat`, random order)
- **Settings**: `tc=1+0.02`, `Hash=16`, `Threads=1`, pentanomial SPRT `elo0=0.00`, `elo1=2.00`, `alpha=0.05`, `beta=0.05` (`LLR` bounds `[-2.94, 2.94]`), bounded to 100 rounds (200 games) in CI to keep runner usage moderate.

## Experiment Log

| ID | Change | Commit | Games | W / D / L | Elo (95% CI) | LLR | Status |
|---|---|---|---|---|---|---|---|
| `base` | Unmodified Stockfish `2ff5946` vs `2ff5946` (CI run `52127375444`) | `5a4cf8c` | 120 | — | — | — | Completed (`fastchess` exit 0; raw log URL blocked locally) |
| `exp-01` | `src/search.cpp`: gate near-cutoff NMP `depth--` on `!improving` (CI run `52128695175`) | `95f29d3` | 200 | 52 / 87 / 61 | -15.65 +/- 28.65 | -0.09 | Failed / Reverted (`31fa166`); `Ptnml [3, 29, 44, 22, 2]`, LOS 14.14% |

All engine source files in `src/` match unmodified Stockfish `2ff5946d54275183b5b32224ff5ecad22d325ebd`. No strength gain over Stockfish is claimed.

## Compute Required for a Conclusive Test

Testing a genuine Stockfish search patch at standard Fishtest bounds (`[0.00, 2.00]` Elo, `alpha = beta = 0.05`, pentanomial) with `UHO_4060_v4.epd` (~44–65% draw rate) requires far more games than a moderate CI check:

- **STC (`10+0.1`s, 1 thread)**: typically **15,000–40,000 games** (~15–20 s/game), or **~85–220 CPU-hours** (~21–55 hours on a 4-vCPU runner).
- **LTC (`60+0.6`s, 1 thread)**: typically **60,000–120,000 games** (~90–110 s/game), or **~1,500–3,000 CPU-hours**.
- Even at ultra-fast CI blitz (`1+0.02`s, ~3 s/game), 20,000 games requires **~17 CPU-hours** (~4+ hours on a 4-vCPU GitHub runner), which exceeds moderate per-PR CI limits.

To run a conclusive local SPRT on a multi-core machine:

```sh
./fastchess \
  -rounds 10000 -games 2 -repeat -concurrency "$(nproc)" \
  -openings file=UHO_4060_v4.epd format=epd order=random \
  -engine name=Adjourn cmd=./adjourn/src/stockfish \
  -engine name=Stockfish cmd=./baseline/src/stockfish \
  -each proto=uci tc=10+0.1 option.Hash=16 option.Threads=1 \
  -sprt elo0=0 elo1=2 alpha=0.05 beta=0.05 \
  -ratinginterval 100 -report penta=true
```
