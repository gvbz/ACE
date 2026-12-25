# AC:Unreal client, gvbz fork

A fork of Thwargle's AC:Unreal client (https://github.com/Thwargle/ace)
with a few added options. The original README is in the repository root.

Screenshots of each change, on and off: [Comparisons.md](Comparisons.md)

## Branches

- `master` matches Thwargle's repository.
- `gvbz` has the changes below, on top of client v188 (2026.12.23.188). The v158 changes are part of Thwargle's client since v159 (pull request #1), and Max Fog Distance with the Far Terrain Horizon band since v164 (pull request #2), with his later changes.

## Changes in v188

- Thwargle's v188 is merged.
- AC++ keeps writing its log file, `ACUnreal.log`, at every start. Thwargle's client writes one only when it is started with `-log`.

## Changes in v187

- Thwargle's v186 and v187 are merged.
- Far Lights: a distant light now looks close to the lamp, fire or lit room it stands for, so the change to the client's own light is hard to see. It gets smaller with distance down to a pinpoint, lit rooms show by day too, and lamps light the ground out to 320 m.
- Stress route (a measuring tool, nothing shows in play): `personal.StressRoute.Run` moves the character along a fixed run through heavy landblocks, then to crowds of creatures, and writes every frame's times.
- Landblock crossings without hitches: ground textures are prepared in the background and a landblock is placed once it has them, and trees, rocks and far scenery come in over several frames. Running across landblock borders no longer stops the picture. Always on.

  ![Frames over 20 ms, frames over 50 ms and the worst frame of a run, before and after](comparisons/landblock-crossings_performance.png)

  Measured in the packaged client on an RTX 5080 at 3440x1440, each value the middle of three runs: a run moves the character at the fastest running speed along the same 8.7 km through heavy landblocks, about 60 landblock crossings in 6 minutes.

- AC++: main menu windows have no `Pin`, so their tabs and `Settings` are always in reach. `Quick-show pinned windows (hold)` always has a key: Left Control where it has none, also after a keymap import. Settings, Game Play has a `Keybinds` button, red buttons that are not available are grey, the small ones and `Split` too (the blue ones on Game Play turn a darker blue), and Fellowship bars, Map, Atlas and Keybinds rows are easier to read.

## Changes in v185

- AC++ release channel: the client installs as AC++, beside AC:Unreal, and updates itself from this fork's releases, on a test or stable channel. Its build number shows on the login screen. Builds: [Releases](https://github.com/gvbz/ACE/releases)
- A target picked on the Compass or in Find Target stays selected up to 192 m, also when out of view.
- Terrain Shadows: hills shade the land, buildings and trees behind them at any distance, at sunrise, sunset and by moonlight, with no shadow maps. On by default (Settings, Config).
- Fixed Shadows: object shadows are measured from the character, not the camera, so they no longer come and go when the camera zooms out or turns. Always on at Shadows High and Cinematic; no longer an option.
- World pack: on first start the client reads the DAT files once (about 15 seconds, in the background) and keeps a file that describes the whole world. Caches no longer rebuild when a DAT file's date changes, and the terrain texture cache holds 4 GB.
- AC++: brighter hovered rows in lists and drop-down lists, and brighter hovered and selected rows in the tables of the Quests and Community pages.
- Sky Visibility: valleys, gullies and the feet of cliffs get less ambient light than open ground, which gives low ground depth at dusk and at night. On by default (Settings, Config).
- Far Lights: distant lamps, fires and lit rooms show as points of light out to the horizon, by night and, for flames, by day. Lamps light the ground from farther away. On by default (Settings, Config).
- Loading from the character: what is loaded, lit, heard and casts a shadow is measured from the character, not the camera, so nothing comes or goes when the camera zooms or turns. Always on.
- Far buildings: far buildings come from the world pack's building index, so towns are there with the far terrain and no longer wait for their landblock. Buildings are drawn out to 24 landblocks, as far as their size shows, and a building's rooms never appear before the building.
- Far terrain in pieces: the full-detail ground reaches 24 landblocks and is kept in pieces between landblock crossings, so a crossing no longer rebuilds it. Running across landblocks hitches less than before.

  ![Game thread time of one landblock crossing, before and after, at three places](comparisons/far-buildings_performance.png)

  Measured in a test that draws offscreen at 1920x1080 on an RTX 5080, not in the packaged client, each value the middle of three runs: a run moves across a landblock every 0.4 s, and the time is that of the far terrain's work on the game thread for one crossing.


## Changes in v179

- AC++: a completely revamped user interface for the AC:Unreal client
  with modern quality of life features, in place of the retail windows:
  one main menu window with Backpack, Community, Spells, Character,
  Quests, World and Settings, pack windows, the Shortcut Menu and
  Auxiliary Menu with macros and automation functions, chat windows, a
  Compass and a Map, and a size of its own (Interface Scale, 80 to
  120 %). On by default on the first install of this client. Turn it on
  or off with the `AC++` entry in Plugin Manager; turning it off brings
  back the retail windows. Manual: [AC++](ACpp/README.md)

## Changes in v163

- Fog Colors by Weather: with `Use imported AC2 sky` on, the fog at
  sunrise and sunset is recolored from atmospheric color tables based
  on real-world sky colors, with a different table for each server
  weather: Clear uses the clear sky table, Sunny the hazy table,
  Cloudy the foggy table, and Rainy the overcast and rainy table.
  Each table gives colors for each twilight phase (on clear days
  golden hour, civil and nautical twilight, night, blue hour and
  dawn), at the horizon, mid-sky and zenith. The fog follows the
  phases through sunrise and sunset in the horizon colors, and the
  horizon band (the sky just above the land) in the mid-sky colors.
  The tables change the hue and saturation of the AC2 fog, but its
  brightness stays the AC2 sky's (adjusted per weather), so the base
  feel of the AC2 sky is kept. Rain weakens the colors, and each day
  shifts them slightly. `Fog Colors by Weather` toggle (off by
  default) and `Fog Color Saturation` (0 to 1.5, default 0.35). Test
  controls are in the Development Dashboard's Fog tab. This truly
  creates a 1 in 1000 sunrise.
- Smooth light direction: with `Use imported AC2 sky` on, the light
  turns gradually when the sun or the large moon rises or sets and
  at midnight, instead of turning in one frame. Test controls are in
  the Development Dashboard's Lighting tab.
- macOS build: the client compiles on macOS with Unreal Engine 5.8
  (not tried on 5.9), and launcher profiles save there the same way
  as on Linux. Saving
  passwords is off by default; when turned on, they are kept in a
  profile file only the user's account can read. Windows is
  unchanged. Contributed by advis61
  (https://github.com/gvbz/ACE/pull/1). The edits are in the
  client's launcher, login, plugin and world bake files, without
  `// personal:` markers.

## Changes in v161

Max Fog Distance and Far Terrain Horizon were sent to Thwargle in pull request #2 and are part of his client since v164.

- Max Fog Distance: the fog never reaches past the set distance, in
  any weather (`Max Fog Distance`, 5 to 43 landblocks, default 11; 43
  is no limit). Below 43 the fog starts at 3 landblocks in clear
  weather by day and lets 27 % of the distant land show through, and
  the far terrain textures stop at the limit. It applies with the far
  terrain on.
- Far Terrain Horizon: with it on, the horizon band is drawn at 73 %
  opacity, so the horizon line shows through the haze.
- Development Dashboard: a bundled Lua plugin (off until enabled in
  Manage Plugins) with test controls for the fork's `personal.` console
  variables (Far Terrain, Far Scenery and Far Rooms tabs; values are not
  saved), and an Admin tab with server admin commands, saved locations,
  place suggestions and map coordinates, for a server where the
  character is an admin. It uses a new plugin service `dev`.
  Since client v166, bundled plugins are not packaged; for a packaged client, copy the `devdash` folder into its `Saved/ClientPlugins/Installed` folder.

How each change was built: [Plan_History_git.md](Plan_History_git.md)

Added code is in `Personal` folders and files named `Personal*`. Edits
in existing files are marked `// personal:`.

## License

AGPL-3.0, the same as the original. See LICENSE.

## v158

Sent to Thwargle in pull request #1 and part of his client since v159, with his later changes.

- Camera: a height slider for the third person camera (1.5, the client's
  height, to 5). `Save Camera Position` keeps the distance and pitch
  between sessions, and `Free Camera Restriction` gives one zoom limit at
  every angle (both off by default).
- Far terrain: one low-detail terrain mesh past the loaded landblocks,
  out to the `Far Terrain Radius` setting (43 to 96 landblocks, default
  43). The `Far Terrain` toggle turns it on and off (off by default).
- Far terrain objects: trees, rocks, buildings and other objects are
  drawn past the landblocks where the client draws its own, out to the
  `Far Terrain Objects Radius` setting (3 to 24 landblocks, default 6),
  with simpler models further out (`Far Terrain Objects` toggle, off by
  default). `Hide Far Terrain with Fog` removes the ones past the fog
  end (off by default). It applies with the far terrain on.
- Far terrain textures: the far terrain within about 2.7 km is drawn
  with the same terrain textures as the loaded terrain (`Far Terrain
  Textures` toggle, off by default). It applies with the far terrain on.
- Sky horizon: the night sky continues below eye level, so no bright
  strip shows between the far terrain and the sky from sunset to dawn
  (`Far Terrain Horizon` toggle, off by default). It applies with the
  far terrain on.
- Far terrain rooms: far buildings show the rooms behind their windows
  and other openings, with the rooms' own lights at night, and their
  doors get dark panels until the door itself is there (`Far Terrain
  Rooms` toggle, off by default). It applies with the far terrain
  objects on.
- The far terrain options stay on inside buildings, for the view out of
  doors and windows, and turn off in dungeons.
