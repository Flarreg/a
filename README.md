# MemLeak Lab

A Geometry Dash mod for picking apart the ending of MEMORY LEAK (the GDC2 version): the three orbiting planets, the code you enter by dying in the windows, and the check at the end. It writes down what the planets do on every physics step and can test seeds and codes by itself.

It changes the game while it's on: noclip, faster physics, automatic restarts, forced deaths and moved planets, depending on the settings. Turn off **Enabled** in the mod's settings when you just want to play.

Needs Geometry Dash 2.2091 and Geode 6.1.0. The current version is 4.1.0.

## Download

- [Windows, Steam Deck and Linux](https://github.com/Flarreg/a/releases/tag/lab-2091-win)
- [Windows and iOS in one file](https://github.com/Flarreg/a/releases/tag/lab-2091)

Put `memleak.logger.geode` in Geode's `mods` folder and restart the game. What the modes do is in [about.md](about.md), which is also the mod's page in the game.

## The code

| File | What it does |
|---|---|
| `src/main.cpp` | hooks into the game and calls the rest |
| `src/Settings` | reads the mod's settings |
| `src/Level` | finds the planets, their markers and the end check |
| `src/Logs` | the CSV files |
| `src/SeedTest` | Seed sweep and Verify |
| `src/ForceTest` | Force test |
| `src/AutoTest` | Auto test and Macro mode |
| `src/RealPath` | speed portals, speed override and the freeze test |
| `src/Preset.cpp` | the settings this version starts with |

GitHub builds the Windows version on every push, only to check that it compiles. To put a new version up for download, open **Actions**, pick **Build MemLeak Lab** and press **Run workflow**. That replaces the files in both downloads above.

## My other mods

These have their own branches here:

- **Physics Lab** measures the game's physics: [code](https://github.com/Flarreg/a/tree/physics-lab), [download](https://github.com/Flarreg/a/tree/physics-lab-download)
- **Sharp Textures** gives level textures 2x detail for 4K showcases: [code](https://github.com/Flarreg/a/tree/sharp-textures)

Old MemLeak versions are on the [old](https://github.com/Flarreg/a/tree/old) branch.
