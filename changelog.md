# v1.7.1

- **Your tier is now the main thing on the Level Trails screen:** a big medal for your rank, a bar showing how close the next tier is, and a card with the hardest level you have beaten.
- **Tier-up popup:** when you beat a rated level and leave it, a popup appears only if that raised your tier. Unrated demons don't count.
- **Your Trail is about 100 levels** (Levels in Your Trail now goes from 30 to 150, default 100). It ends at a Demon List level between #90 and #150, never harder. If the list can't be reached it falls back to a comparable demon.
- Removed the option to set your tier by hand. It is always worked out from the levels you have beaten.
- Fixed a build error in the space theme.

# v1.7.0

- **Settings button** in the top right of the main Trails page and of every trail map.
- **Themes now change the whole scene,** not just the colours:
  - Volcano: lava cap and streams, smoke from the side peaks, drifting embers, a lava sea and burnt trees
  - Desert: sandstone layers, cacti, dunes below and hot-air balloons
  - Night: an aurora, shooting stars and stars
  - Ocean: palm trees, waterfalls, a sea with sailboats
  - Candy: frosting on top, sprinkles, lollipop trees, floating sweets and a cream sea
  - Space: planets, nebulae, crystals, asteroids and a flying saucer
- Removed the stray white lines on the mountain.
- The castle is smaller and sits on a smaller ledge.
- **Level menu:** right-click a level (or hold it on a phone) and a small menu pops up right above it, instead of a whole new window.
- New main page: your rank card with a progress bar to the next rank, and a line under each button saying what it does.
- New map header with a progress bar.
- The Trail button on the Create page has thicker borders, like the other buttons.

# v1.6.1

- **Share a trail:** every saved trail has a **Share** button that copies a short code. Send it to a friend, they open Saved Trails and press **Import**, and the exact same trail appears for them.
- **New map theme: Space** (a purple starry sky). Pick it in the mod settings.

# v1.6.0

- **Settings!** Open Level Trails in Geode's mod list and press the gear:
  - **Map theme:** Mountain, Volcano, Desert, Night (stars and a moon), Ocean (a sea under the island) or Candy
  - **Unlock every level**, **Moving scenery**, **Celebration effects**, **Sound effects**, **Numbers on levels**, **Flag on the castle**
  - **Progress path colour:** Gold, Green, Cyan, Pink or White
  - **Hold a level to change it**, and **How much easier or harder** the Easier and Harder buttons go
  - **Levels in Your Trail** (10 to 40) and **Where Your Trail starts** (a rank below you, at your level, or from the bottom)
  - **Recommended level difficulty** for the Rank screen (Gentle, Normal or Tough)

# v1.5.1

- Right-click a level on the map (or hold it down for a second, which also works on Android) to change it: **Reroll** it for a different level of the same difficulty, find one **Easier** or **Harder** (a little), or **Skip** it. The map, your saved copy and Your Trail all update. Levels you already beat and the castle at the top can't be changed

# v1.5.0

- The last level of every trail is now a castle on top of the mountain, with a flag on its tallest tower. It is grey and locked until you reach it, glows in the colour of its difficulty when it opens, and turns gold with red roofs when you beat it
- Removed the "click three times to unlock" trick. There is now a setting, **Unlock every level**, in the mod's settings (off by default)
- Saved Trails: each card has a small mountain-and-castle picture instead of the coloured square and stripe, and the castle in the picture turns gold when you have finished the trail

# v1.4.4

- Fixed getting rate limited by Geometry Dash when you have beaten a lot of levels. The scan now goes at a gentler pace, and when GD stops answering it tells apart "those levels are deleted" from "the servers are limiting me": it waits (20 to 80 seconds, shown on screen) and tries again instead of hammering the servers. If GD keeps refusing, it stops with your progress saved, so Try again later carries on from where it left off

# v1.4.3

- The Rank screen now recommends a **next level to beat**: a rated level a little above your current level that you haven't beaten, picked from the best-liked ones. "Open level" takes you to it in GD, and "Another" gives you a different one

# v1.4.2

- Custom Trail: a **Choose Level** button opens GD's search, where the level buttons say "Choose". The level you choose becomes the goal of the trail (typing a level ID still works)
- Custom Trail length is now automatic: the further the goal is above your level, the more levels of preparation. A small gear in the corner of the Custom Trail window lets you set your own number instead

# v1.4.1

- The Trail page is now just GD's dark blue background with simple blue mountains (no glowing path)
- The Ranks tile is now the **Rank** tile: your rank on the ladder, what the next rank needs, how many levels of what difficulty would get you there, and your hardest levels. The friends and top-player boards are gone
- Fixed the "3" on the podium icon sitting too low
- Your Trail now starts a rank below yours (a Medium Demon starts on an Easy Demon) instead of right at your level, and a trail you haven't started that opens far above your level is replaced
- Making a **New** Your Trail now replaces every level (none of the old ones come back, and the summit changes too), and the levels you unlocked by clicking are locked again. The warning says so. Levels you beat in GD stay beaten
- Unlocking a level by clicking it three times now unlocks every level before it too
- The little player figure on the mountain is gone

# v1.4.0

- New **Ranks** tile on the Trail page: a rank ladder (Beginner up to Legend) with your rank marked and what the next one needs, your 10 hardest beaten levels, and two leaderboards from Geometry Dash itself: your friends and the top players, ranked by demons beaten (you are highlighted)
- Your level is now worked out from your hardest levels (the ten hardest count, each a bit less than the one above), so a lot of easy levels can't pull your rank down
- The levels are no longer read again every time you press Trail: levels that Geometry Dash can't find any more are remembered as gone
- The Trail page has a new look: GD's dark background with a glowing trail winding up a mountain
- Fixed the loading screen, where the circle sat on top of the text

# v1.3.0

- Renamed to **Level Trails**. It works for any rated level, not just demons, so new players can use it too. (This is a new mod ID: delete the old Demon Trails file. Saved trails and unlocks start fresh.)
- Trails now start with star levels (Easy, Normal, Hard, Harder, Insane) taken from Geometry Dash's best-liked rated levels, then climb into demons. Your level is worked out from every rated level you have beaten. Auto levels, platformers and 2-player levels are never used.
- Your Trail starts at your level (new players start at 2 stars) and climbs to the hardest demon.
- Custom Trail accepts the ID of any rated level.
- The mountain is now a floating island in a daytime sky, in the style of the Trail icon, with a small copy of it behind the main Trail page.
- Stats counts stars as well as demon tiers.
- The Trail button on the Create page lines up better with its neighbours.

# v1.2.1

- Click a locked level three times to unlock it. The hint under the level name counts down ("Locked. Click 2 more times to unlock")
- The map now updates when you come back from playing a level: if you beat the level you were on, the player climbs to the next one and it unlocks

# v1.2.0

- Your Trail is now a long climb: it starts at your level and goes all the way up to the hardest demon on the list. It is kept between visits, so it doesn't change while you climb it (press New on its map to build a fresh one)
- Trails now start a little easier: your level is worked out more carefully, and custom trails begin a bit below it, so the first level is a warm-up
- The mountain looks different as you climb: meadow, forest, rock, then snow, with a night sky, moon and northern lights, birds, trees, rocks, drifting clouds and a sign where the trail begins
- Fixed the squares: the clouds, the level stops and the path are drawn properly now, and clouds pass in front of the mountain and behind the path stops
- The back arrow is no longer hidden behind the dark bar on the map
- Startpos: the button on list cells is much smaller, and the search now only keeps levels that use the same song as the real level, so a different level with the same name is left out
- Saved Trails has a new look: a card for each trail with a progress bar
- Stats is now a full screen with a level badge and a coloured chart

# v1.1.0

- New: Saved Trails. Custom trails are saved automatically, and any trail can be saved with the Save button
- The mountain map is now tall and scrolls. Each level unlocks only after the one before it is beaten, with a climbing player icon, unlock effects, fireflies, snow and drifting clouds
- Hover a stop (PC) or tap it (Android) to see the level's name; click it to open the level page
- Your Trail now climbs toward your first extreme demon
- Startpos button on the level page of trail levels, and a smaller Startpos button on the list cells
- Trails are built from the GDDL ratings list and Geometry Dash's own servers. gdladder.com is not contacted any more, so no more "too many requests" errors
- Fixed the first scan sitting on "Getting ready" until you pressed Try again
- Fixed the spinner that stayed on the menu
- Removed Tier Trails and Random Trail
- The Trail button on the Create page sits a little lower, in line with the others

# v1.0.0

- First release
