# MemLeak Lab

Logs and tests the three planets at the end of MEMORY LEAK (GDC2 version).

**This changes the game while it's on.** Built-in noclip works in every level, not just MEMORY LEAK. Turn off **Enabled** and restart the level to play normally.

The first time this version loads, it sets itself up for a seed sweep of 8421308 on the real path. Your own changes after that are kept.

## Modes

- **Log only:** records one run in full detail.
- **Seed sweep:** tries every seed in the Seeds list, saves the planets' full path and restarts for the next one.
- **Verify:** the same, but only records whether the planets land.
- **Force test:** puts the planets on their markers at the end check and records whether the game accepts it.

**Auto test** plays through by itself in practice mode, placing checkpoints and dying at the spots you list. **Macro mode** enters a code for you, then restarts so your macro bot can do a normal run.

## Files

Everything is saved as CSV files in the mod's save folder, `geode/mods/memleak.logger`. The planets are logged between x 31000 and 36500.
