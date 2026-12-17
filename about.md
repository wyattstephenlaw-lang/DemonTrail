# Level Trails

> ## REQUIRES two mods: Node IDs and GDDL Integration
> **Node IDs** (`geode.node-ids`) places the Trail button on the Create page. **GDDL Integration** (`b1rtek.gddlintegration`) is the GDDL mod that keeps the ratings list on your device. Geode installs both for you automatically when you install this mod. If the Trail button is missing, open the Geode menu and make sure both are installed and enabled.

Adds a **Trail** button to the Create menu. It sits in the bottom row, right before Search. Press it and Level Trails looks at the rated levels you have beaten, then builds step-by-step trails of levels that climb toward harder ones, all the way up to the hardest demons. It works for **everyone**: new players start with easy star levels, and demons are placed with [GDDL](https://gdladder.com) ratings.

## The first time

The first time you press Trail, the mod downloads the GDDL ratings list in one go (the same public list GDDL Integration uses, so it never floods GDDL's website), then has Geometry Dash tell it the stars of every level you have completed (and matches the demons against GDDL). A loading screen shows each step and how many levels it has found. **This can take a minute.** The answers are saved, so next time only new levels are checked.

## The Trail menu

- **Your Trail:** a tall mountain map you scroll up. The stops are a winding path that climbs from your level all the way to the top of the Demon List (#1), with as many levels as that takes. It is kept between visits, so it doesn't shift while you climb (press **New** on the map for a fresh one). Each level **unlocks only after you beat the one before it**. Your player icon stands on the level you are on and climbs when you beat one. Hover a stop (or tap it on Android) to see its name, click it to open the level page. Right-click or hold a stop to **reroll** it or **skip** it (skipping opens the next level). A **List** button shows the same trail as a normal level list.
- **Custom Trail:** type the **level ID** (required) of any rated level, choose 3 to 25 levels and how hard the first level is (the gear), and get a trail like **"Bloodbath Trail"** that climbs from your level up to it. Any rated level works, from an easy 2-star level to the hardest demon. Custom trails are saved automatically.
- **Saved Trails:** every trail you have saved, with your progress in each. Open or delete them. Trails opened from Your Trail can be saved with the Save button.
- **Rank:** your rank on a ladder of 13 ranks, from Fire (the lowest) through Ice, Poison, Shadow, Lava, Earth, Blood, Metal, Light and Soul to Void, Cosmos and Eternity, what the next rank needs, how many levels of which difficulty would get you there, and a recommended next level to beat.
- **Stats:** a full screen with your level badge and a chart of the levels you have beaten, grouped by stars and demon tier. Press **Recheck** to scan your levels again.

Trail levels, and any demon you look up, get a **Startpos** button on the level page (trail levels also on the list) that searches for the level's name followed by "st" to find startpos copies.

## Good to know

- Needs an internet connection the first time. Ratings come from GDDL. The downloaded list is kept for a few days, and if a download ever fails, the saved copy (or GDDL Integration's own list) is used.
- Platformers and auto levels are left out. 2-player levels can be the goal of a Custom Trail, but are never picked as the levels on the way.
- Levels with stars (Easy to Insane) are used for the early part of a trail. They come from Geometry Dash's own "most liked" search, so they are the best-liked rated levels.
- Your level leans on your ten hardest beaten levels (the hardest counts the most), so lots of easy levels can't drag it down.
- Demons need a GDDL rating to be used.
- 2-player levels are never picked for the path, only as the Custom Trail goal you choose.
- **Tier ups:** your tier is the main thing on the Level Trails screen. When you beat a rated level and leave it, a popup tells you if that moved you up a tier. Unrated demons don't count.
- **Similar levels:** on any level page, the **Yin Yang** button lists levels that play like it and are about as hard. For demons it uses GDDL skill tags (Wave, Timings, Flow...); for star levels it lists the same difficulty and length.
- **Medals:** the medal changes shape as your rank rises, from a plain disc to a many-pointed star. The number inside it is your tier.
