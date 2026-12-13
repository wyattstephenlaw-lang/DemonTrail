# Trail

> ## REQUIRES two mods: Node IDs and GDDL Integration
> **Node IDs** (`geode.node-ids`) places the Trail button on the Create page. **GDDL Integration** (`b1rtek.gddlintegration`) is the GDDL mod that keeps the ratings list on your device. Geode installs both for you automatically when you install this mod. If the Trail button is missing, open the Geode menu and make sure both are installed and enabled.

Adds a **Trail** button to the Create menu. It sits in the bottom row, right before Search. Press it and Demon Trails looks at the classic demons you have beaten, then uses [GDDL](https://gdladder.com) ratings to build step-by-step trails of levels that climb toward harder demons.

## The first time

The first time you press Trail, the mod downloads the GDDL ratings list in one go (the same public list GDDL Integration uses, so it never floods GDDL's website), matches it against every level you have completed, and has Geometry Dash confirm which ones are classic demons. A loading screen shows each step and how many demons it has found. **This can take a minute.** The answers are saved, so next time only new levels are checked.

## The Trail menu

- **Your Trail:** a tall mountain map you scroll up. About thirty demons are the stops on a winding path, climbing from your level all the way to the hardest demon on the list. It is kept between visits, so it doesn't shift while you climb (press **New** on the map for a fresh one). Each level **unlocks only after you beat the one before it**. Your player icon stands on the level you are on and climbs when you beat one. Hover a stop (or tap it on Android) to see its name, click it to open the level page. A **List** button shows the same trail as a normal level list.
- **Custom Trail:** type the demon's **level ID** (required), choose 3 to 25 levels, and get a trail like **"Bloodbath Trail"** that climbs from your level up to that demon. Any demon works, not only extremes. Custom trails are saved automatically.
- **Saved Trails:** every trail you have saved, with your progress in each. Open or delete them. Trails opened from Your Trail can be saved with the Save button.
- **Stats:** a full screen with your level badge and a chart of the demons you have beaten in each tier. You can nudge your level up or down, or press **Recheck** to scan your levels again.

Trail levels get a **Startpos** button (on the list and on the level page) that searches for the level's name followed by "st" to find startpos copies.

## Good to know

- Needs an internet connection the first time. Ratings come from GDDL. The downloaded list is kept for a few days, and if a download ever fails, the saved copy (or GDDL Integration's own list) is used.
- Platformer demons are left out: only classic levels count.
- Your level is the average of your few hardest classic demons, so a couple of lucky hard ones among lots of easy ones don't throw it off.
- Only demons with a GDDL rating can be used.
- 2-player levels are left out of trails (they still count as demons you've beaten, and you can still make a trail up to one by typing its level ID).
