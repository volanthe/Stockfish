# Adjourn Strength Experiments

## Environment & Constraints

- **Base revision**: `2ff5946d54275183b5b32224ff5ecad22d325ebd` (`master`)
- **Required network**: `nn-36f9fbc7c134.nnue` (`Network::Version = 0x6a448afa`, `Network::hash = 0x9a4fcb66`)
- **CPU**: Intel Xeon @ 2.60 GHz, 1 physical core / 2 logical threads (`x86-64-avx512icl`)
- **RAM**: 3939 MB
- **Outbound network allowlist**: `github.com`, `codeload.github.com`, `api.github.com`, `registry.npmjs.org`, `pypi.org`, `files.pythonhosted.org`

## Official NNUE Network Verification

| Source checked | Result | Reason |
|---|---|---|
| `https://tests.stockfishchess.org/api/nn/nn-36f9fbc7c134.nnue` | Failed | Host blocked by sandbox egress allowlist |
| `https://github.com/official-stockfish/networks/raw/master/nn-36f9fbc7c134.nnue` | Failed | HTTP 302 redirects to `media.githubusercontent.com` (Git LFS), blocked by egress allowlist |
| `https://github.com/official-stockfish/networks.git/info/lfs/objects/batch` | Failed | HTTP 403 (`Resource not accessible by integration`) |
| `https://github.com/official-stockfish/Stockfish/releases/download/sf_19/...` | Failed | HTTP 302 redirects to `objects.githubusercontent.com`, blocked by egress allowlist; older net |
| `https://registry.npmjs.org/stockfish/-/stockfish-19.0.2.tgz` (`stockfish-19.wasm`) | Incompatible | Contains `nn-1a298aa575a0.nnue` (`Network::hash = 0xa85b2205` != `0x9a4fcb66`) |

Without `nn-36f9fbc7c134.nnue`, `Stockfish::Eval::NNUE::Network::verify()` terminates with `EXIT_FAILURE` on any `go` or `eval` command. Using a zero-weight synthetic network is invalid for strength testing and was not used for any benchmark or match.

## Hardware Throughput & SPRT Feasibility

- Stockfish SPRT testing at STC (`10+0.1`s, bounds `[0.00, 2.00]` or `[0.50, 2.50]`, `alpha = beta = 0.05`) typically requires 20,000–100,000+ games due to high draw rates (~50–70% in UHO books) and small per-patch Elo deltas (~0.5–2.0 Elo).
- On 1 physical core (1 sequential game without CPU contention), 30,000 games at `5+0.05`s (~10 s/game) requires ~83 hours (~3.5 days).

## Baseline & Experiments

No baseline match or SPRT experiments were run in this environment because:
1. Official `nn-36f9fbc7c134.nnue` cannot be fetched through the sandbox egress allowlist.
2. Available compute (1 physical core / 2 logical threads) cannot complete statistically significant Stockfish-level SPRT matches within session limits.

No engine changes were made in `src/`. Adjourn engine strength is currently **identical to unmodified Stockfish `2ff5946`**; no strength improvement is claimed.

| ID | Change | Base | Games | W / D / L | Elo (95% CI) | LLR | Status |
|---|---|---|---|---|---|---|---|
| `base` | Unmodified Stockfish `2ff5946` | — | 0 | — | — | — | Blocked (no official NNUE net / insufficient hardware) |
