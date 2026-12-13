# Demon Trails

A Geode mod for Geometry Dash 2.2091 by zoomport.

> **Requires the Node IDs mod** (`geode.node-ids`) and the **GDDL Integration mod** (`b1rtek.gddlintegration`). Geode installs both automatically as dependencies.

It adds a **Trail** button to the Create menu page: bottom row, second to last, right before Search. It opens a Demon Progression-style menu:

| Button | What it does |
| --- | --- |
| Your Trail | A mountain map: ten demons climbing from just above your level, as stops on a path up the mountain. |
| Custom Trail | Builds a trail of 3 to 25 levels up to any demon whose level ID you type, for example "Bloodbath Trail". |
| Tier Trails | Builds a climb through a band of GDDL tiers (1-5, 6-10 and so on up to 36-39). |
| Random Trail | Picks a random demon a bit above your level and builds a trail to it. |
| Stats | Your estimated level and demons per tier band. Lower / Higher / Auto, and Recheck. |

Trails are shown as GD's normal level list (10 per page). Each level gets its tier and number in the trail, and a **Startpos** button that searches the level's name plus " st", for example "Bloodbath st". A progress bar shows how many levels of the trail you have beaten.

## How it works

- **Ratings** come from [GDDL](https://gdladder.com) (`/api/levels`). Any demon with a GDDL rating can be a trail target.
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
