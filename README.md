# Demon Trails

A Geode mod for Geometry Dash 2.2091 by zoomport.

> **Requires the Node IDs mod** (`geode.node-ids`) and the **GDDL Integration mod** (`b1rtek.gddlintegration`). Geode installs both automatically as dependencies.

It adds a **Trail** button to the Create menu page: bottom row, second to last, right before Search. It opens a Demon Progression-style menu:

| Button | What it does |
| --- | --- |
| Your Trail | A tall mountain map you scroll up: about thirty demons climbing from your level all the way to the hardest demon on the list. It is kept between visits (press New on the map for a fresh one). Each level unlocks after you beat the one before it. |
| Custom Trail | Builds a trail of 3 to 25 levels up to any demon whose level ID you type, for example "Bloodbath Trail". Saved automatically. |
| Saved Trails | Your saved trails and your progress in each. |
| Stats | A full screen with your level badge and a chart of demons per tier. -1 / Auto / +1, and Recheck. |

Hover a stop on the map (PC) or tap it (Android) to see its name; click to open the level page. Trail levels also get a **Startpos** button, on the list and on the level page, that searches the level's name plus " st".

## How it works

- **Ratings** come from the public GDDL ratings spreadsheet (the same one GDDL Integration uses). The mod never contacts gdladder.com. Any demon with a GDDL rating can be a trail target.
- **The first time you press Trail**, the mod downloads the GDDL ratings list once (the same public spreadsheet GDDL Integration uses), matches it against every level your save says you completed, then asks Geometry Dash about the matches (ten at a time) to drop platformers. A loading screen shows each step. The answers are saved, so later it only checks new levels. If the download fails it falls back to its saved copy, then to GDDL Integration's own saved list.
- **Your level** is the k-th hardest classic demon you have beaten (k grows as you beat more demons), so a few lucky hard demons among lots of easy ones don't inflate it. You can change it in **Stats**.
- **Trails** split the climb from your level to the target into evenly spaced rating steps and pick a popular classic demon near each step.
- Platformer demons are left out.

## Limits

- It needs an internet connection.
- Only demons with a GDDL rating are used.
- Startpos search finds copies only if their name contains the original name followed by "st".
- It is Windows and Android only.

## Building

1. Put these files in a GitHub repo.
2. Run the **Build Geode Mod** workflow in the Actions tab.
3. Download the `.geode` file from the finished run.
- Trails leave out 2-player levels. They still count as demons you've beaten, and you can target one by its level ID.
