# Physics Lab

Geode mod for Geometry Dash 2.2091 (Windows) that measures the game's physics. What it does for the player: [about.md](about.md).

| Folder | Content |
|---|---|
| `tools/make_tests.py` | the test levels and inputs, written to `resources/tests.json` |
| `src/core` | test file, runner, log format; no game code, tested by `tests/run.sh` |
| `src/game` | hooks, logger, dumps, recorder |
| `src/ui` | panel and cover |
| `tools/read_results.py` | turns the results zip into answers |

A `tests.json` in `geode/physics-lab` replaces the built-in tests, so new tests need no new build.

GitHub Actions builds the `.geode` file on every push.
