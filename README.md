# MemLeak Logger (read-only diagnostics)

Logs, every physics tick while the player is between X 31000 and 36500 in MEMORY LEAK:
items 574 (planet seed), 629 (entered code), 628, 2003; the three planet collision blocks;
the three hidden markers; the two end-check blocks; player position. Also a row on every reset.
It changes nothing in the game.

## Versions
Targets Geode 6.1.0 and Geometry Dash 2.2091. If your versions differ, change `"geode"` and `"gd"` in `mod.json`.

## Build (no compiler needed)
1. Create a new GitHub repository and upload these files (keep the `.github/workflows` folder).
2. The **Actions** tab builds it automatically. Download the **Build Output** artifact.
3. Put `memleak.logger.geode` into your Geode `mods` folder and restart GD.

## Use
1. Logging is per physics tick, so FPS doesn't matter. Turn on Noclip (e.g. Eclipse Menu). Leave Speedhack off.
2. Play the verifier's version (MEMORY LEAK GDC2) from the very start through the planets to the end.
   Noclip is fine. Practice mode is fine.
3. The CSV is in the mod's save folder (`geode/mods/memleak.logger/` inside your GD save folder,
   e.g. `%LOCALAPPDATA%\GeometryDash\geode\mods\memleak.logger\` on Windows).
4. Send the CSV.
