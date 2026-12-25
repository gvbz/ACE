# Plan history (gvbz with the Development Dashboard, Fog Colors by Weather, Smooth light direction and AC++, plus the macOS build, client v188, 2026.12.23.188)

How each change in this fork was built: files, settings, how it works, tests, measurements, what it depends on in Thwargle's client, and what is still open. One section per change, oldest first, then an idea that was tried and dropped. Screenshots of each change, on and off, are in [Comparisons.md](Comparisons.md).

Code paths are under `Unreal/Plugins/ACEClient/Source/ACEClient` unless stated. T = a file from Thwargle's repository; every edit in one is marked `// personal: <feature>`. Line numbers are for gvbz at 156bdf587. Files the client writes are in its `Saved` folder (`Unreal/Saved` in the editor; the packaged client has its own). Measurements are from a packaged client on an RTX 5080 at 3440x1440.

## 1. Camera

| | |
|---|---|
| Merged | Client v155, commit 0feafd03e |
| Changed | 2026-11-16, commit 47a2e4015, client v158: the lowest height is retail's 1.5 (was 0.5) |
| Changed | 2026-11-16, commit 156bdf587, client v158: the saved position and the 450 zoom limit became the options `Save Camera Position` and `Free Camera Restriction`, both off by default |
| Settings | `Camera Height` (`PersonalCameraHeight`), 1.5 to 5 AC units, default 1.5 (retail's height, `ACECameraRetail::DefaultPivotZAc`). `Save Camera Position` (`PersonalCameraSave`), check box, off. `Free Camera Restriction` (`PersonalCameraFree`), check box, off |

### What it does

- Camera height: the point the third-person camera orbits around can be raised above the character's feet, from retail's height up. Until 47a2e4015 it could also be lowered, to 0.5.
- `Free Camera Restriction` on: zooming out stops at 450 AC units at every camera angle. Off (default): Thwargle's limit, `ACECameraRetail::MaximumArmLength`, which bounds each horizontal axis to 10 units and the height to 450 (so 450 only from straight above, about 10.5 at pitch -17). Before 156bdf587 the 450 limit was always on.
- `Save Camera Position` on: camera distance and pitch are kept between sessions. Off (default): retail defaults at login, nothing written; values saved earlier stay in the file. Before 156bdf587 it was always on.
- With both off and the height at 1.5, the camera is Thwargle's.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalCamera.h/.cpp` | Namespace `PersonalCamera`: constants, option keys `SaveKey`/`FreeKey`, `SavePosition`, `FreeZoom`, `PivotHeightAc`, `MaxArmLength`, `Restore`, `Update` |
| `Private/Tests/Personal/PersonalCameraTests.cpp` | Tests `ACE.Personal.Camera` (own settings file `Saved/Automation/PersonalCameraFixture.ini`) |
| T `Private/ACEPlayerController.cpp` line 93 | Include |
| T `ACEPlayerController.cpp` line 3862, `ApplyRetailCameraPivot` | Pivot height from `PersonalCamera::PivotHeightAc(bCameraInHead)` in place of the retail constant |
| T `ACEPlayerController.cpp` line 4263, `UpdateOrbitCamera` | `PersonalCamera::Restore(...)` right after `ResetCameraToRetailDefaults` |
| T `ACEPlayerController.cpp` line 4317, `UpdateOrbitCamera` | `PersonalCamera::Update(...)` at the end of the function, every frame |
| T `ACEPlayerController.cpp` line 4403, `StepCameraZoom` | Zoom-out stops at `PersonalCamera::MaxArmLength(Boom->GetRelativeRotation(),ScaleCm)` in place of `ACECameraRetail::MaximumArmLength(Boom->GetRelativeRotation(),ScaleCm)` |
| T `Public/ACERuntimeOptions.h` lines 14 to 16 | Rows `{PersonalCameraHeight, "Camera Height", 1.5, 1.5, 5}`, `{PersonalCameraSave, "Save Camera Position", 0, 0, 1}`, `{PersonalCameraFree, "Free Camera Restriction", 0, 0, 1}`. `ACERuntimeOptions::Get` and `Set` clamp to the row's range, so an older saved height below 1.5 reads as 1.5; the slider takes its range from the row |
| T `Private/UI/ACEVideoSettingsWidget.cpp` lines 117 to 119 | `PersonalCameraHeight` in the camera slider list (between `CameraAdjustment` and `FieldOfViewDegrees`); then the two check boxes (`UPersonalOptionCheckBox::Make`, 272 x 20), before `Align camera to slope` |

All edits are one line, marked `// personal: camera`. `Private/Tests/ACECameraEdgeTests.cpp` had one added line until 156bdf587; it is unchanged from Thwargle's again.

### How it works

- `SavePosition()`, `FreeZoom()`: the two option rows, read every call (`ACERuntimeOptions::Get > 0.5`), so the check boxes apply without a relog.
- `PivotHeightAc(bInHead)`: first person returns retail's `ACECameraRetail::DefaultPivotZAc` (1.5); third person returns the `PersonalCameraHeight` option. The caller multiplies by `GetCameraScaleCm()`.
- Limits: `MaxDistanceAc` 450, `MinDistanceAc` 0.5, pitch -89 to 20 degrees. `MaxArmLength(Rotation, ScaleCm)` = 450 x scale with `FreeZoom()`, else `ACECameraRetail::MaximumArmLength(Rotation, ScaleCm)`.
- `Restore(Boom, UserArmLength, ScaleCm)`: with `SavePosition()` on, reads `Distance` and `Pitch` from section `personal.Camera` of `GameUserSettings.ini`, sets the pitch (clamped), then the arm length clamped to `MaxArmLength` at that pitch (and to 450). Runs after the client resets the camera to retail defaults at login. With no saved values, or the option off, the retail defaults stay. Then it records the current position as seen, and as saved only with the option on.
- `Update(...)`: called every frame. With `SavePosition()` off it writes nothing and marks the position as not saved, so turning the option on writes the current position after 1 second, moved or not. With it on: when distance and pitch have been unchanged for 1 second and differ from the saved values, writes both and flushes the file. Not saved in first person, look-down or map view. A login alone does not write the file.
- Turning `Free Camera Restriction` off while zoomed out past the angle limit: the camera stays; zooming in works; zooming out is refused until inside the limit (the zoom loop stops at a step out of bounds). Nothing else limits zooming out: `SyncUserCameraArmLength` only keeps the minimum, the 10-unit cap at `ACEPlayerController.cpp` lines 4224 to 4228 is look-down only, and `ApplyCameraOffset`, map mode and the reset set fixed lengths (checked in v158).
- Distance is stored in AC units, so it does not depend on the world scale.
- State is in file-level variables (one camera, game thread only).

### Tests (`ACE.Personal.Camera`)

Height range; both rows exist and are off by default (an unknown key reads as 1); `MaxArmLength` equals `MaximumArmLength` at pitch -89, -45, -20, 0 with Free off and 45000 (scale 100) with Free on; Save off: a saved position is not applied and nothing is written after the delay; turning Save on writes the unmoved position; Save on with Free off: a saved 450 at pitch -17 comes back limited to the angle limit; Save and Free on: the delay, special views, restore and clamps. `ACE.RetailParity.CameraAndEdges` passes unchanged: it runs on its own empty settings file (`CameraFixture.ini`), so Free Camera Restriction is off there whatever a player saved.

### Baseline

Not measured: nothing drawn changes, so no frame-time or memory cost is expected (47a2e4015 and 156bdf587, v158).

### Depends on (Thwargle's code)

`ApplyRetailCameraPivot`, `UpdateOrbitCamera`, `StepCameraZoom`, `ResetCameraToRetailDefaults`, `UserCameraArmLength`, `GetCameraScaleCm`, `bCameraInHead`, `bCameraLookDown`, `bCameraMapMode`; `ACECameraRetail::DefaultPivotZAc`, `MaximumArmLength`, `CloserMinLengthAc`, `ZoomMultiplier`; `ACERuntimeOptions::Get`; the settings window's `Section`, `Fixed`, `Label`, `RoundToggle`, `Box`. If `ACECameraEdgeTests.cpp` stops using its own settings file, Free Camera Restriction saved on would break its zoom-limit step.

### For later features

- A crosshair or aimed-combat view has to account for the pivot height: the camera may not orbit a fixed 1.5 units above the feet.
- Any new camera mode that should not overwrite the saved position must be added to the `bSpecialView` argument of `Update`.
- The zoom limit applies to mouse-wheel and key steps in `StepCameraZoom` only; other code that sets the arm length is not limited by it.
- The settings window's Defaults button does not reset `UPersonalOptionCheckBox` check boxes (as for the far options).

## 2. Far terrain

| | |
|---|---|
| Merged | 2026-11-11, client v155, commit 4f171d272 |
| Changed | 2026-11-12 by far terrain textures (section 3), commit d20621031 |
| Changed | 2026-11-13, commit f2c7e6e20, client v157: check box `Far Terrain`, radius 43 to 96. See "Settings" below |
| Changed | 2026-11-14 by far scenery (section 5), commit bd40e8370: off by default; shown inside buildings too (`NeedsExteriorTerrain` in place of "indoor cell"), hidden in dungeons, portal space and at login; a number under the slider |
| Changed | 2026-12-21 by section 19: the full-detail ground reaches 24 landblocks and is kept in pieces; the mesh below draws what is past it |
| Settings | Check box `Far Terrain` (`PersonalFarTerrain`), off by default since bd40e8370 (on before), saves and applies at once. Slider `Far Terrain Radius` (`PersonalFarTerrainRadius`), 43 to 96 landblocks, default 43. Until f2c7e6e20: 0 = off, default 48, max 96 |

### What it does

One mesh (the shell) continues the terrain from the edge of the loaded landblocks out to the radius setting. No collision, no shadows.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalFarTerrainBake.h/.cpp` | World data: height and terrain type of every 24 m cell corner, read from the DAT files and cached |
| `Private/Personal/PersonalFarTerrainMesh.h/.cpp` | Builds the shell's vertex, triangle, normal and UV arrays |
| `Private/Personal/PersonalFarTerrainSubsystem.h/.cpp` | World subsystem: follows the player, owns the actor, mesh, material and texture |
| `Private/Personal/PersonalFarTerrain.h/.cpp` | Namespace `PersonalFarTerrain`: `OptionKey`, `RadiusKey`, `IsOn()`, `Radius()` (f2c7e6e20) |
| `Private/Tests/Personal/PersonalFarTerrainBakeTests.cpp`, `PersonalFarTerrainShellTests.cpp` | Tests `ACE.Personal.FarTerrain.Bake` and `ACE.Personal.FarTerrain.Shell` |
| T `Public/ACERuntimeOptions.h` lines 32 and 33 | Rows `{PersonalFarTerrain, "Far Terrain", 0, 0, 1}` and `{PersonalFarTerrainRadius, "Far Terrain Radius", 43, 43, 96}` |
| T `Private/UI/ACEVideoSettingsWidget.cpp` lines 146 to 148 | The `Far Terrain` check box, the slider (step 1) and the number under it |
| T `Public/ACEDatSubsystem.h` line 309 | Added getter `GetWorldEmissiveScale()` |

The edits are one line each, marked `// personal: far-terrain` (the number under the slider is marked `far-scenery`).

### World bake (`FPersonalFarTerrainBake`)

- Grid: 2041 x 2041 cell corners (255 landblocks x 8 cells + 1). Index `X * Dim + Y`, X and Y in cells from the world's low corner. Lookups outside the world return the edge value.
- Per corner: `HeightIndex` (uint8 into `HeightTable[256]`, AC units, from the region file in the portal DAT), `TerrainRaw` (low 7 bits of the DAT terrain word: road in bits 0-1, terrain type in bits 2-6) and `TerrainCode` (terrain type 0 to 31, or 32 = road; derived from `TerrainRaw` with `CodeOfRaw`). Since bd40e8370 also `SceneType`.
- `Palette[33]`: one average color per terrain code, sampled from the client's own baked terrain textures (`FACELandblockMeshBuilder::BakePCode`, every eighth pixel). The bytes are averaged as they are, the way the mips of loaded terrain are made, so both look the same from far away.
- Height levels: level 0 is the real heights. Levels 1 to 4 have one sample every 2, 4, 8, 16 cells, each a 1-2-1 average of the level below. `HeightAt(Level, X, Y)` takes world cell coordinates at every level.
- Color texture pixels: 2048 x 2048, one texel per cell; freed after the texture is created.
- Reading: opens its own handles to `client_portal.dat` and `client_cell_1.dat` (the game's cell DAT handle is not public and shares a lock with terrain streaming). Reads all 65,025 landblocks `0xXXYYFFFF` with `ACEDatUnpack::UnpackCellLandblock`. Fails if more than half are missing.
- Cache: `Unreal/Saved/Personal/FarTerrain_<key>.bin`, magic `PAFT`, version 5 since bd40e8370 (12.5 MB). Key = hash of path, size and modified time of both DAT files, plus the version. Levels and color pixels are rebuilt at each load, not cached.
- Timing: about 5 s for the first build; later starts load the cache. Log lines start with `PersonalFarTerrain:`.
- Threading: `LoadOrBuildAsync` runs on the thread pool and returns a shared pointer (`FBakePtr`). After that the bake is read-only, except that the game thread empties `ColorPixels` once.
- Failure: one warning, the pointer stays null, the shell stays off for the session.

### Shell mesh (`PersonalFarTerrainMesh::Build`)

- Square rings of quads around the center landblock, built from the inside out.
- Quad size per level K: 24, 48, 96, 192, 384 m (1, 2, 4, 8, 16 cells).
- Reach: level 0 reaches `FineLimit = max(8, HoleRadius + 1)` landblocks; each next level reaches twice as far; the last level ends at the radius. At Landscape Radius 5 the levels end at 8, 16, 32, 64 and the radius.
- Holes: landblocks the client has spawned are left out, per landblock, so the shell fits any loaded shape. Only level 0 borders loaded terrain.
- Join with loaded terrain: level 0 uses the real heights and the same diagonal per cell (`FACELandblockMeshBuilder::GetSplitDir`), so there is no gap or step.
- Between levels: a border vertex takes the coarser level's height, or the midpoint of its two coarser neighbors, so there are no cracks. Border vertices are shared.
- Normals: central difference of `HeightAt(K, ...)` over one step each side (48 m at level 0, up to 768 m at level 4). AC normal is (-SlopeX, -SlopeY, 1); `AceVectorToUnreal` flips X, so the code stores (SlopeX, -SlopeY, 1).
- UVs: `(cell + 0.5) / 2048` into the color texture.
- Vertices are relative to the low corner of the center landblock; the actor sits at `PersonalFarTerrainMesh::Origin(Center, WorldScale)`.
- Size: about 100,000 triangles.
- Two triangle lists over the same vertices: `Triangles` with `UVs` (color map) and `DetailTriangles` with `DetailUVs` (detail texture, section 3).

### Subsystem (`UPersonalFarTerrainSubsystem`)

- World subsystem, game worlds only. A timer calls `Update()` every 0.1 s; nothing runs per frame.
- Finds the `UACETerrainPresenterComponent` in the world and reads `LoadRadius`, `WorldScale` and `IsLandblockSpawned`.
- Player landblock from `UACEClientSubsystem::GetPlayerPosition().CellId`.
- Hidden when `PersonalFarTerrain::IsOn()` is false, at login, in portal space (`IsInPortalSpace`), in a cell where `NeedsExteriorTerrain` is false (a dungeon), or while the player's landblock is not yet spawned.
- Rebuild when the center landblock, the radius or the set of spawned landblocks (within `LoadRadius + 2`) changes. The arrays are built on a worker and applied on the game thread with `CreateMeshSection_LinearColor`. One build at a time.
- Material: a dynamic instance of the land material (`UACEDatSubsystem::EnsureAceLandMaterialBase`), so fog and day and night lighting match the terrain. Parameters set: `ACETexture` = color texture, `LandDepthBias` = 100 cm (loaded terrain wins where both cover the same ground), `EmissiveStrength` = `GetWorldEmissiveScale()` when it changes.
- Texture: `FACEDatTextureResolver::CreateTransientRgbaWithMips`, clamped, trilinear. Outside the world it repeats the edge color.
- Console: `personal.FarTerrain.Freeze` (stop following the player), `personal.FarTerrain.Wireframe` (editor builds).

### Settings (f2c7e6e20)

With the sky horizon feature (section 4), a small radius leaves a band of black with stars under the cloud rim. At Mizuda (90.25S 8.65E, hilltop about 172 m above the sea) it starts below radius 32 or 33. The slider starts at 43 (45% of 96), which covers ground up to about 230 m above the far terrain's edge (`radius = height / 5.36 m`). From higher ground a thin band can still show at 43. The 43 is in one place, the option row (as default and as minimum).

- `PersonalFarTerrain::IsOn()`: the check box is on and the saved radius does not round to 0. Before the check box, radius 0 turned the far terrain off, so a saved 0 still means off.
- `ACERuntimeOptions::Get` and `Set` limit a value to the row's range, so a saved 0 comes back as 43. `IsOn()` therefore reads the saved radius itself: `GConfig->GetFloat("ACE.Presentation", "PersonalFarTerrainRadius", ..., GGameUserSettingsIni)`.
- `PersonalFarTerrain::Radius()`: `Get` rounded to a whole number. A saved 1 to 42 is used as 43; a saved 48 stays 48.
- The subsystem's `Update()` uses `IsOn() ? Radius() : 0`.
- The slider takes its range from the option row (`AddValue`).
- The check box works without a relog: the subsystem reads the settings every 0.1 s, and `UPersonalOptionCheckBox::Changed` builds the sky again for `PersonalFarTerrain` (section 4).
- Tests: the settings part of `ACE.Personal.FarTerrain.Shell` (range, nothing saved, saved 0, 1, 42, 43, 48, 96 and others, slider at its lowest, check box). It uses a fixture settings file.
- A failed world bake is not part of `IsOn()`: that state is inside the subsystem object.
- Known gap: the settings window's Apply saves every slider, so with an old saved 0 any Apply writes 43 and the far terrain comes on. Nothing builds the sky again then, so the stars extension is missing until the next sky build (next game day, a portal, or a toggle of either check box).

### Checked

- Build; `ACE.Personal`, `ACE.RetailParity.CameraAndEdges`, `ACE.RetailParity.Weather`, `ACE.RetailParity.NetworkWeather` pass with `-RenderOffscreen` (2026-11-13). In game at Mizuda 90.25S 8.65E (v157): the slider starts at 43 with no cut-off, Far Terrain off and on again works, no strip at the horizon.
- Clear weather (Mizuda 90.25S 8.67E, v157): the outer edge of the shell does not show past the fog end.
- Brightness between loaded terrain and the far terrain: no fix needed. `FACELandblockMeshBuilder::BuildLandblock` produces down-facing normals, but `AcePrepareLandSectionLighting` (`ACEDatSubsystem.cpp`) flips them up before every `CreateMeshSection_LinearColor` call in `ApplyLandblockToProceduralMesh`. The shell's normals point up too, and both use the land material with the same parameters except `LandDepthBias`. In game there is no significant step; the far terrain may be slightly lighter.

### Baseline

FPS overlay, Landscape Radius 5.

| Spot | Client and commit | Before | After | Memory | Notes |
|---|---|---|---|---|---|
| Mizuda 90.4S 8.8E (before), 90.25S 8.65E (after), radius 96 | v155, 4f171d272 | 218 FPS, 4.6 ms, no far terrain | 225 FPS, 4.4 ms | not measured | Before in Rainy, after in hazy daylight from another camera angle; not the same session, so it shows no cost, not an exact one |
| Mizuda 90.24S 9.17E, camera high above the land, radius 48 | v155, 4f171d272 | not measured | 199 FPS, 5.0 ms | not measured | Much more land in view |
| Mizuda 90.25S 8.67E, clear weather | v157 | not measured | 221 FPS, 4.5 ms | not measured | The shell's edge does not show past the fog end |
| Mizuda 90.25S 8.65E, looking over the sea, radius 96, with far terrain textures and the horizon on | v157, f2c7e6e20 | not measured | 215 FPS, 4.6 ms | 1,983 MB system, 3,114 MB video (no before) | Daylight, haze; settings window open |
| Hoshino 81.02N 43.56W, fresh sessions minutes apart, radius 78, with textures and horizon on | v157, bd40e8370 | every far option off: 1,711 MB system, 2,827 MB video | 1,878 MB system, 2,957 MB video | +167 MB system, +130 MB video | Memory only; far terrain, textures and horizon together |

### What differs from the first design

- 24 m quads next to loaded terrain (design: 192 m), five levels up to 384 m (design: three, up to 768 m).
- Land material with a color texture (design: vertex colors on `M_ACEVertexColor_v1`).
- Holes follow the spawned landblocks (design: one square hole).
- Bake keeps every cell corner (design: landblock corners only).
- Maximum radius 96.

### Depends on (Thwargle's code)

`EnsureAceLandMaterialBase` and material parameters `ACETexture`, `EmissiveStrength`, `LandDepthBias`; `IsLandblockSpawned`, `LoadRadius`, `WorldScale`, `NeedsExteriorTerrain`; `GetSplitDir`, `BakePCode`, `GetPalCode`, `EnsureTexMerge`, `VertexDim`, `RegionFileId`; `UnpackCellLandblock`, `UnpackRegionLandHeightTable`; `IsInPortalSpace`, `GetDatDirectory`; the settings section name `ACE.Presentation` and the clamp in `ACERuntimeOptions::Get`. A rename shows as a build error. The join relies on the client drawing loaded landblocks at full detail (v155); if coarse rings come back, the join needs rework.

### For later features

- The bake is a world height source. `HeightAt(X, Y)` and `HeightAt(Level, X, Y)` work for any cell in the world, loaded or not.
- The bake is owned by the subsystem and only loads when the shell is first needed. A feature that needs it earlier, or with the far terrain off, has to request it itself or move ownership. `UPersonalFarTerrainSubsystem::GetBake()` shares it.
- Changing what the cache file holds needs a new `FarTerrainCacheVersion`.
- The shell uses the land material, so any change to that material or to land lighting applies to it too.
- Past the textured part (section 3), colors are one average per terrain type and roads are one color. No water surface on the shell.

### Open

None.

## 3. Far terrain textures

| | |
|---|---|
| Merged | 2026-11-12, client v155, commit d20621031 |
| Setting | Check box `Far Terrain Textures` (`PersonalFarTerrainTextures`), off by default since bd40e8370 (on before), saves at once. Has an effect only with the far terrain on |

### What it does

The far terrain within 14 landblocks of the player (about 2.7 km) is drawn with the same terrain textures as loaded terrain, roads included. Farther out it keeps the flat color map. About 85 MB of video memory and about the same system memory (from the texture size).

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalFarTerrainDetail.h/.cpp` | The detail texture: content, tile cache, what to upload after a move |
| `Private/Personal/PersonalOptionCheckBox.h/.cpp` | Reusable check box for any on/off row of `ACERuntimeOptions` |
| `Private/Personal/PersonalFarTerrainBake.h/.cpp` | Changed: keeps road flags (`TerrainRaw`), `PalCodeAt`, byte averaging |
| `Private/Personal/PersonalFarTerrainMesh.h/.cpp` | Changed: second triangle list and UV set for the textured part |
| `Private/Personal/PersonalFarTerrainSubsystem.h/.cpp` | Changed: owns the detail texture and material, two mesh sections |
| `Private/Tests/Personal/PersonalFarTerrainDetailTests.cpp` | Test `ACE.Personal.FarTerrain.Detail` |
| T `Public/ACERuntimeOptions.h` line 36 | Row `{PersonalFarTerrainTextures, "Far Terrain Textures", 0, 0, 1}` |
| T `Private/UI/ACEVideoSettingsWidget.cpp` line 30 | Include |
| T `Private/UI/ACEVideoSettingsWidget.cpp` line 154 | The check box, below Far Terrain Rooms |

The edits are marked `// personal: far-textures`.

### Detail texture (`FPersonalFarTerrainDetail`, namespace `PersonalFarTerrainDetail`)

- One 4096 x 4096 texture, 16 pixels per 24 m cell, so 256 cells or 32 landblocks across. 13 mips.
- It wraps: world cell (X, Y) is always at pixel (X x 16, Y x 16) modulo 4096. Mesh UVs (`CornerUV`: cell / 256, not wrapped) do not depend on where the player is, and a move of one landblock rewrites only the landblocks that came into range.
- Holds landblocks center - 16 to center + 15 (`TextureRings` 16). The mesh uses center - 14 to center + 14 (`MeshRings` 14), two rings fewer, so a texture and a mesh made one landblock apart still fit. `Covers` is true when texture and mesh centers are at most one landblock apart.
- Tiles: per terrain palette code (`Bake.PalCodeAt`, the same code loaded terrain uses for the cell), the texture from `BakePCode` (1024 px source) reduced with `FACEDatTextureResolver::BuildOpaqueMip` to 16, 8, 4, 2 and 1 pixels (341 pixels per tile). Stored already turned to match loaded terrain's mapping (U = 1 - x, V = 1 - y in `BuildLandblock`, `CornerU` and `CornerV`).
- A code with no texture falls back to the flat color.
- Mips smaller than one pixel per cell mix cells, so they are rebuilt from the 1-pixel-per-cell mip (`LastCellMip`) after every update.
- `Update(Bake, Center, BakeTile, Out)` returns the rectangles to upload. When more than a quarter of the landblocks changed it sends whole mips.
- Tile cache: `Unreal/Saved/Personal/FarTerrainTiles_<key>.bin`, magic `PAFD`, version 1, same key as the world bake. Loaded on first use, saved after an update that made new tiles.
- DAT access: own handles and an own `FACELandblockMeshBuilder` (`MakeDatTileSource`), opened on first use, used from one thread at a time.
- Measured in the test (Mizuda): first texture 10.0 s for 349 tiles with no cache; one landblock step 5.5 ms.

### In the subsystem

- `UpdateDetail(Center, DatDirectory)` runs from `Update()`. Work is done on a worker; `ApplyDetail` copies the uploads into the texture on the game thread with `UpdateTextureRegions`. One update at a time (`bDetailBusy`).
- The texture is a transient `PF_B8G8R8A8` sRGB `UTexture2D`. `DetailMaterial` is a second dynamic instance of the land material with `ACETexture` = detail texture and the same `LandDepthBias` and `EmissiveStrength` as the shell material.
- Mesh section 0 is the flat-color part, section 1 the textured part. The mesh is rebuilt when the detail center it was built for changes. With the option off, or before the first texture is ready, everything is in section 0.
- `PersonalFarTerrainMesh::Build` takes an optional `DetailCells` rectangle (`MeshCells(TextureCenter)`); quads fully inside it go to `DetailTriangles`.

### Check box (`UPersonalOptionCheckBox`)

`Make(WidgetTree, Style, Label, Key, Tooltip)` creates a check box for an on/off option row. It shows the saved value when the window is built and writes a change at once (`ACERuntimeOptions::Set`, then a flush of `GameUserSettings.ini`), so it does not use the Apply button. The key is also the widget name, so it cannot contain a dot. The Defaults button does not reset it.

### Baseline

Not measured: about 220 FPS with it on was reported in game (v155, d20621031); spot, weather and frame time were not recorded. Memory together with the far terrain and horizon is in section 2.

### Depends on (Thwargle's code)

Everything in section 2, plus `FACEDatTextureResolver::BuildOpaqueMip`, `FACELandblockMeshBuilder::GetPalCode`, `BakePCode`, `EnsureTexMerge`, `UACEHoverTooltipWidget::SetWidgetTooltip`, `ACERuntimeOptions::Set`. It relies on the cell texture mapping in `BuildLandblock` (`CornerU`, `CornerV`); if that changes, the textures turn at the join.

### For later features

- New on/off settings can use `UPersonalOptionCheckBox` with one line in the settings widget.
- `Bake.PalCodeAt(X, Y)` gives the terrain palette code of any cell in the world.
- The textured part and loaded terrain use the same material and textures, so a remaining difference between them is geometry, normals or lighting, not texture.

## 4. Sky horizon

| | |
|---|---|
| Merged | 2026-11-13, client v157, commit 15da55025 |
| Changed | 2026-11-13, commit f2c7e6e20: the feature is off when the far terrain is off |
| Changed | 2026-11-14, commit bd40e8370: label `Far Terrain Horizon` (was `Night Sky To Horizon`), off by default (was on) |
| Setting | Check box `Far Terrain Horizon` (`PersonalSkyHorizon`), off by default, saves and applies at once. Has an effect only with the far terrain on (`PersonalFarTerrain::IsOn()`, section 2) |

### What it does

The stars layer of the sky (`0x010015EF`) is the upper half of a cube, open at the bottom, so it ends at eye level. Below eye level the day dome is not covered at night and showed as a bright strip between the far terrain and the sky. The walls of the stars layer now continue straight down by the cube's half-width (to -45 degrees at the wall centers, -35.3 at the corners), below the dome's lowest edge (-25.5). Nothing above eye level changes. With the option off the sky is as before.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalSkyHorizon.h/.cpp` | Namespace `PersonalSkyHorizon`: `StarsGfxId`, `OptionKey`, `ExtendRim`, `ExtendSection`, `RebuildSky` |
| `Private/Personal/PersonalOptionCheckBox.cpp` | Changed: after saving `PersonalSkyHorizon` or `PersonalFarTerrain` it calls `RebuildSky` |
| `Private/Tests/Personal/PersonalSkyHorizonTests.cpp` | Test `ACE.Personal.SkyHorizon` |
| T `Private/ACESkyDomeActor.cpp` line 27 | Include |
| T `Private/ACESkyDomeActor.cpp` line 474, `RebuildSlotMesh` | `PersonalSkyHorizon::ExtendSection(GfxId, Verts, Triangles, Norms, UVs, Colors)` right after the loop that applies the bind transform, before the textured and the vertex-color path split |
| T `Public/ACERuntimeOptions.h` line 37 | Row `{PersonalSkyHorizon, "Far Terrain Horizon", 0, 0, 1}` |
| T `Private/UI/ACEVideoSettingsWidget.cpp` line 155 | The check box, the last of the far rows |
| T `Private/Tests/ACERetailWeatherTests.cpp` lines 31 and 41 | Include, and the option set to 0 for the length of `ACE.RetailParity.Weather` (restored at the end) |

All edits are marked `// personal: sky-horizon`.

### How it works

- `ExtendSection` runs for every section of every sky mesh. It does nothing unless the gfx id is `StarsGfxId`, the option is on and `PersonalFarTerrain::IsOn()` is true: with the far terrain off the sky is the same as in Thwargle's client, whatever the check box says. It logs `PersonalSkyHorizon: stars layer extended below eye level by N triangles` at each sky build.
- `ExtendRim(Vertices, Triangles, Normals, UVs, Colors)` is a pure function on the section's arrays, in component space (Z up, after the bind transform):
  - Corners are matched by position (tolerance 0.0001 of the largest coordinate), because the mesh builder gives every polygon its own vertices.
  - A face is counted once per set of corners, so a back face (same corners, other winding) is the same face.
  - A rim edge has both ends at height 0, belongs to one face, and that face's third corner is above it.
  - Per rim edge and per triangle on it (front and back), it adds two vertices straight below the ends, lower by the half-width (largest |X| or |Y| of the rim), and two triangles `To, From, below From` and `To, below From, below To`, which face the same way as the triangle above.
  - UVs: the change per unit of height is taken from the triangle above and continued, so the texture keeps its scale and direction. Normals and colors are copied from the rim vertex.
  - Existing entries are not changed and stay first. Returns the triangles added; 0 for a closed mesh, no edge at 0, an index out of range, or empty input.
- `RebuildSky` calls `AACESkyDomeActor::InvalidateAndRebuild` (public; the call the client makes after a portal) on every sky actor in a game world. The sky is gone for a moment and weather effects restart.
- The sky materials (`bRetailSky` in `CreateAceOverlayMaterial`) move every vertex out along the eye ray by a factor of 1024 and test depth, so the added quads draw behind terrain like the rest of the sky.

### Sky facts (DAT, checked 2026-11-13, v157)

- Stars section: surface `0x0800004D`, 60 vertices, 20 triangles (10 polygons, each with a back face). 16 triangles and 16 vertices are added. Half-width 2627 m at sky scale 250 (`WorldScale` 100 x `SkyDistanceScale` 2.5). Rim at exactly 0.
- Stars UVs: 0.398 to 4.602 across a wall, 1.449 (top) to 3.551 (rim) down; the texture tiles about 4.2 x 2.1 times per wall. Below the rim it continues to 5.652. Material: `M_ACESkyTranslucentWrap`, one-sided.
- The stars are obj[1] in all 20 day groups, not timed, angle 0: never tilted. Heading changes turn the layer about the vertical axis only.
- Stars transparency by day fraction (same in every group): 0 from 0.96 to 0.16, 70 at 0.21, 100 from 0.27 to 0.84, 30 at 0.90.
- Day groups: 0, 1, 2, 4, 5, 6 Sunny; 8, 10, 11 Clear; 12, 13, 14 Cloudy; 3, 7, 9, 15 to 19 Rainy. Sunny, Clear and Cloudy have 7 objects; Rainy has 17 or 19 (rain cylinders `0x01004C44`, `0x01004C42` and effect scripts).
- Domes (obj[0]): `0x010015EE`, `0x010015F0`, `0x010015F1`, `0x010015F2`, all 84 vertices from 45.0 down to -25.5 degrees.
- Cloud layer: every group has one (props 0x2, scrolling): `0x01004C36`, `0x01004C37`, `0x01004C38`, `0x010015B6` (Sunny), `0x01004C39`, `0x01004C3A` (Clear), `0x01004C35` (Cloudy, Rainy). 72 vertices from 90.0 down to -1.6 degrees; only `0x010015B6` (group 6) ends at 0.0. Opaque from day fraction 0.02 to 0.96, luminosity 15 at night; fully transparent only at midnight.
- A Dereth day is 7620 s. The weather changes at day fraction 0.

### What differs from the first design

- The call is after the bind transform loop, not before the textured `CreateMeshSection_LinearColor`, so one line covers both paths.
- The check box applies at once through `InvalidateAndRebuild`, not at the next sky rebuild.
- A 4 degree limit on the extension was considered and dropped: the depth of the extension stays as built, and the band under the clouds is avoided by the far terrain radius starting at 43 (section 2, "Settings").
- `ACERetailWeatherTests.cpp`: with the option on, `ACE.RetailParity.Weather` failed in two places: "Sky retains authored vertices and winding" (it compares the drawn stars mesh with the DAT mesh) and "Rainy night horizon retains its authored purple tint in every direction" (it expects the purple dome below eye level). The test now runs with the option off, which also checks that the sky is unchanged then.
- Every weather has a cloud layer, and its rim at -1.6 degrees is where the picture now changes below eye level (see Open).

### Checked

- Build; `ACE.Personal`, `ACE.RetailParity.Weather` and `ACE.RetailParity.NetworkWeather` pass with `-RenderOffscreen` (2026-11-13). Full `ACE` suite not run.
- Captures of the weather test (Rainy, day fraction 0.1, no terrain, option on against off): from 0 to -1.6 degrees the color matches the sky above (88, 54, 80 against 87, 54, 79; it was 113, 72, 119). Below -1.6 it is black with stars (8, 5, 5) where it was the dome (85, 50, 95).
- In game, editor, Rainy, day fraction 0.88 to 0.95 (dusk into night): good.
- Packaged client (f2c7e6e20, v157), Mizuda 90.25S 8.65E: no strip at the horizon at dusk or night; with Far Terrain off the check box changes nothing; with it on again the far terrain and sky come back without a relog.

### Baseline

Not measured: no frame-time or memory compare with the option on and off was made (v157, 15da55025). Readings with far terrain, textures and horizon on together are in section 2.

### Depends on (Thwargle's code)

`AACESkyDomeActor::RebuildSlotMesh` (the arrays `Verts`, `Triangles`, `Norms`, `UVs`, `Colors` and the place after the bind transform loop), `InvalidateAndRebuild`, `ACERuntimeOptions::Get`, `UACEHoverTooltipWidget::SetWidgetTooltip`. It relies on the stars mesh staying a half cube with its rim at height 0 and on the stars slot not being tilted; `ACE.Personal.SkyHorizon` checks both against the DAT files. A change to `RebuildSlotMesh` shows as a merge conflict or a build error. If `ACE.RetailParity.Weather` changes, keep the option off for it.

### For later features

- `ExtendRim` works on any section with an open edge at height 0, not only the stars.
- A mesh change for another sky object can use the same place in `RebuildSlotMesh`: `ExtendSection` already gets every section with its gfx id.
- Another setting that needs the sky built again can call `PersonalSkyHorizon::RebuildSky`.
- The sky facts above save reading the DAT again for sky work.

### Open

- Below the cloud rim (-1.6 degrees) the night sky is black with stars instead of the dim dome, with an edge at the rim. It shows where the far terrain ends lower than that. With `Far Terrain Radius` at 43 or more this is left only from ground more than about 230 m above the far terrain's edge. Seen in game at radius 0, 6, 14 and 32, before the slider started at 43.
- Not checked in game: Sunny, Clear, Cloudy, dawn, FPS against the baseline.

## 5. Far scenery (far terrain objects)

| | |
|---|---|
| Merged | 2026-11-14, client v157, commit bd40e8370 |
| Changed | 2026-12-21 by section 19: buildings come from the world pack's index, apart from the units below, and reach as far as the ground is exact |
| Settings | Check box `Far Terrain Objects` (`PersonalFarScenery`), off by default. Slider `Far Terrain Objects Radius` (`PersonalFarSceneryRadius`), 3 to 8 landblocks, default 6, saved with Apply. Check box `Hide Far Terrain with Fog` (`PersonalFarSceneryFog`), off by default |
| Also changed | Defaults of `Far Terrain`, `Far Terrain Textures` and the horizon check box from on to off; the horizon label to `Far Terrain Horizon`; far terrain and far scenery stay on inside buildings |

### What it does

Trees, rocks, stabs and buildings of the landblocks past the client's own scenery (2 landblocks) are drawn out to the radius setting, at the same place and size as when the player gets close. Instances only: no collision, no shadows, no animation, light or sound. Models get simpler with distance. Needs the far terrain on. With the check box off nothing is loaded or drawn.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalFarScenery.h/.cpp` | The rules, no state: rings, size rule, fog ring, wanted set, handoff; the three settings (`IsOn`, `Radius`, `HideWithFog`) and their console variables |
| `Private/Personal/PersonalFarSceneryPlacement.h/.cpp` | Where a landblock's objects go, from the world bake and the DAT files: RegionDesc scenery (an own copy of `UACEDatSubsystem::CollectRegionScenery`), stabs and buildings of the info file. `TypeKey` |
| `Private/Personal/PersonalFarSceneryMeshes.h/.cpp` | The DAT's lower-detail models as own meshes (`Build`, `MakeStaticMesh`); panel meshes for building openings, used by section 6 |
| `Private/Personal/PersonalFarScenerySubsystem.h/.cpp` | `UPersonalFarScenerySubsystem`: streaming, units, components, handoff, measuring tools |
| `Private/Personal/PersonalSliderLabel.h/.cpp` | `UPersonalSliderLabel`: the number under a slider |
| `Private/Personal/PersonalFarTerrainBake.h/.cpp` | Changed: `SceneType` per corner, `TerrainWordAt`, cache version 5 |
| `Private/Personal/PersonalFarTerrainSubsystem.h/.cpp` | Changed: `GetBake()`; shown inside buildings (`NeedsExteriorTerrain`) |
| `Private/Tests/Personal/PersonalFarSceneryTests.cpp` | `ACE.Personal.FarScenery.Placement`, `.Rules`, `.Levels`, `.Draw` |
| T `Public/ACEDatSubsystem.h` line 310 | `float GetWorldFogEndCm() const` |
| T `Public/ACELandblockActor.h` line 95 | `bool IsNearSceneryShown() const { return bFullResDetail && bSceneryQueued && IsSceneryComplete(); }` |
| T `Public/ACERuntimeOptions.h` lines 34, 35 and 38 | The three rows |
| T `Private/UI/ACEVideoSettingsWidget.cpp` lines 31 and 146 to 155 | Include; the far rows in the order Far Terrain, its slider and number, Far Terrain Objects, its slider and number, Hide Far Terrain with Fog, Far Terrain Rooms (section 6), Far Terrain Textures, Far Terrain Horizon |

New edits are marked `// personal: far-scenery`; rows of the other far features keep their own markers.

### Placement (`PersonalFarSceneryPlacement`)

- `Open(DatDirectory)`: own DAT handles, the region scene tables (`0x13000000`) and every scene file, read once on a worker.
- `Place(Bake, Source, LandblockId, OutItems)`: fills a `FACEBuiltLandblockMesh` from the bake and runs `CollectRegionScenery` line for line, with heights from the client's `FACELandblockMeshBuilder::SampleHeightAc`. Cells with a building get no scenery. Then the stabs (`Objects`, placement 101) and buildings of the info file `0xXXYYFFFE`, as `AACELandblockActor::QueueScenery` takes them. Safe on any thread; about 0.1 ms per landblock.
- `TypeKey(Id, Kind)`: an object type is its DAT id plus kind (Region, Stab, Building) in the top two bits; a RegionDesc key is the id. Every map "by Setup id" in the subsystem is by this key. `TypeId`, `TypeKind`, `TypePlacement` (101 for stabs) give the parts.

### Rules (`PersonalFarScenery`)

- Ring: landblocks from the player's, the larger of the two directions. `NearRing` 2, `LastRing` 8 (past it the far terrain is smoothed and objects would not stand on it).
- Wanted set: rings 2 to the radius. Ring 2 is prepared and hidden for the handoff.
- Size rule: an object is drawn out to height x scale x factor (`personal.FarScenery.SizeFactor`, 400, about 4 pixels tall at 3440x1440). A type that cannot be seen from anywhere in its landblock's ring is not created.
- Fog rule (only with `Hide Far Terrain with Fog` on): nothing is created past `FogRing = 1 + floor(fog end / 192 m)`; what exists is kept one ring further.
- Handoff: a ring 2 landblock's far objects are hidden while the client's own scenery there is complete and shown (`IsNearSceneryShown`). No fade.
- Animated types (a default animation) are left out; the client draws at most 3 per landblock as live actors. Buildings are never left out. Scripted stabs (torches) are drawn as the plain object.

### Subsystem

- World subsystem, a timer every 0.1 s, nothing per frame. `Update()` checks the settings and where the player is, then calls `Stream`. Off when `IsOn()` is false; hidden at login, in portal space, and in a cell where `UACETerrainPresenterComponent::NeedsExteriorTerrain` is false (a dungeon). Inside a building it stays on.
- Landblocks are placed on a worker, 64 at a time, nearest first. They are drawn in units: one actor with one instance component per object type. A unit is one landblock in rings up to 2 and a square of `personal.FarScenery.Group` landblocks further out (default 1).
- Meshes: level 0 is the client's own static mesh, asked for with the client's cache key for that kind (scenery and stabs: outdoor lit; buildings: `bStencilHoleClip`), so nothing is built twice. Collision is off at the component. Budget `personal.FarScenery.BudgetMs` (1 ms per update); a new mesh is built one per update.
- Detail levels (`personal.FarScenery.Detail`, 1): full below `MiddleRing` (4), middle from there, simplest from `SimplestRing` (5) and for any landblock past the fog end. The simpler models are the DAT's own (GfxObj degrade tables), built on a worker and used only when they have fewer triangles than the level before. Own meshes are in `LevelMeshes` with the client's outdoor lit materials.
- Buildings: one plain `UStaticMeshComponent` each with the client's shell material, full detail at every ring (the shell material's base is used on plain components only).
- Hide and show past the client's rings is spread over updates (about 40 components each).
- Building openings were filled with grey panels when this was merged; since 9157eec40 they are open unless Far Terrain Rooms is on (section 6).

### Console

`personal.FarScenery.Draw` (-1 follows the check box, 0 off, 1 on; the far terrain is needed either way), `.Radius` (0 follows the slider, else 2 to 8), `.FogRule` (-1 follows the check box), `.SizeFactor`, `.BudgetMs`, `.Group`, `.Detail`, `.MiddleRing`, `.SimplestRing`, `.TestSetup` (measuring: one mesh for every type), commands `.LogFrameRate` and `.ScreenPercentage N`. The packaged client has no console key: it runs lines starting with `personal.` from `Unreal/Saved/Personal/FarSceneryCommands.txt` when the file changes after the client started, and a file `Unreal/Saved/Personal/FarSceneryOff` turns the feature off while it exists.

### Where the cost is

- The cost is GPU geometry: about 0.08 ms per million triangles at Sawato. Not the game thread (2.0 to 2.4 ms throughout), not pixels (half resolution: 0.83 against 0.90 ms), not the number of components (6 times fewer: 0.88 against 0.94 ms), not instances (an 8-triangle mesh for all: 0.07 ms).
- Full detail at radius 8 was 0.97 ms at Sawato (11.7 M triangles) and 0.96 ms at Hoshino (5.75 M); three detail steps 0.62 and 0.59 ms.
- Per border the far objects take 5 to 15 ms of game thread in all, spread over about 1 s, with a longest single update of 1.0 to 2.9 ms. The first fill after login takes 6 to 13 s in the background.
- Placement equals the client's own placement on 78 landblocks (9,978 objects, difference 0).

### Baseline

Landscape Radius 5, Far Terrain on, 2026-11-14. Frame times are 10 s averages from the client's frame counter, off and on in one session at the same view, unless noted. Measured on packaged builds of the feature branch with the same code as bd40e8370.

| Spot | Client and commit | Before | After | Memory | Notes |
|---|---|---|---|---|---|
| Sawato 23.53S 52.70E (`0xC162`), swamp forest, radius 6 (default) | v157, bd40e8370 | 5.89 ms (about 170 FPS) | +0.44 ms (about 158 FPS) | not measured | Clear, by day. Radius 5: +0.31, 7: +0.58, 8: +0.67 ms |
| Hoshino 81.02N 43.56W (`0x48E4`), forest ridge, radius 6 | v157, bd40e8370 | 5.94 ms (about 168 FPS) | +0.42 ms (about 157 FPS) | +98 MB system, +20 MB video (fresh sessions, 1,878 to 1,976 MB and 2,957 to 2,977 MB) | Radius 5: +0.35, 7: +0.50, 8: +0.57 ms |
| Qalabar, town and open land, radius 6 | v157, bd40e8370 | 5.79 ms | +0.10 ms | not measured | About 0.10 ms at every radius |
| Sawato, same view, feature off against the morning baseline | f2c7e6e20 before, bd40e8370 after | 169 FPS, 5.9 ms (FPS overlay) | 176 FPS, 5.7 ms | 1,833 to 1,744 MB system, 2,815 to 2,774 MB video | Off is the client as before; other time of day |
| Sawato, running north across four landblock borders (`0xC162` to `0xC166`) | f2c7e6e20 before; an early build at radius 8 after | 190 to 208 FPS running; lowest 177, 171, 182, 197 FPS | 176 to 197 FPS running; lowest 179, 181, 183, 186 FPS | not measured | FPS overlay read from video. The early build had no size rule or detail steps |
| Sawato and Hoshino, second session, radius 6 | v157, bd40e8370 | off | +0.29 ms Sawato, +0.40 ms Hoshino | not measured | Rainy, dusk |
| Sawato at night, radius 6 | v157, bd40e8370 | off | +0.23 ms with Hide Far Terrain with Fog off, about +0.13 ms with it on | not measured | Rainy; the fog moved during the run, so the second figure is rough |

Login and portal time: 5.1 to 5.4 s with it, 5.2 to 5.9 s without.

### What differs from the first design

- Settings: labels, defaults (off, radius 6) and the fog check box; the first design had `Far Scenery`, on, radius 8, and no fog setting.
- Detail levels, units, the fog switch and the inside-building rule were not in the first design.
- Own meshes for the lower levels, so more than "nothing is built twice" at level 0.
- Animated types are left out; the first design drew them in their rest pose.
- The fog rule is off by default (far objects stay as a skyline in fog and at night).

### Checked

- `ACE.Personal`, `ACE.RetailParity.CameraAndEdges`, `.Weather`, `.NetworkWeather` pass (2026-11-14).
- In game, packaged, 2026-11-14, several hours across Dereth: the handoff looks good; no significant hitching; middle and simplest models look good; far buildings stand on the ground and match close up; the night skyline with the fog rule off looks good; all check boxes and both sliders work without a relog; far features stay on inside buildings and are off in a dungeon.

### Depends on (Thwargle's code)

`CollectRegionScenery` (the placement is a copy: `ACE.Personal.FarScenery.Placement` compares the two and fails when the client's rules change), `SampleHeightAc`, `UnpackRegionSceneTables`, `UnpackScene`, `UnpackLandblockInfo`; `RequestSetupMesh`, `FindSetupMesh`, `GetOrCreateSetupStaticMesh` and its cache key, `BindSetupStaticMeshMaterials`, `GetOrCreateOutdoorLitMaterial`, `TryGetSetupPhysics`; `FACESetupMeshBuilder::BuildSetupWithAppearance` with `bDistanceLevels`, `FACEBuiltSetupPart::Portals` and `DistanceLevels`; `AACELandblockActor` (`bFullResDetail`, `bSceneryQueued`, `IsSceneryComplete`; that it hides building shells when a landblock leaves full detail); `NeedsExteriorTerrain`, `IsLandblockSpawned`, `LoadRadius`, `WorldScale`; `WorldFogEndCm`; the shared fog parameter collection; `ACERuntimeOptions`. The handoff relies on the client drawing its own scenery within 2 landblocks (`SetFullResDetail` in `ACETerrainPresenterComponent.cpp`).

### For later features

- `PersonalFarSceneryPlacement::Place` gives every object of any landblock in the world without loading it.
- `UPersonalSliderLabel::Make` puts a number under any slider with one line in the settings widget.
- `UPersonalFarTerrainSubsystem::GetBake()` shares the world bake.
- A command file and an off file let scripts drive the packaged client; the frame rate line gives frame, game, render and GPU times.

### Open

- First use of an object type costs 5 to 54 ms once (seen as a short hitch when a new type first appears). The time is not the mesh: `0x02000322` takes 39 ms at full detail and at its simplest model with 83 triangles. Most likely the first creation of its materials and textures. Not profiled.
- System memory for far objects is near the 100 MB target (98 MB at Hoshino, radius 6). Where it goes was not looked at.
- Within 2 landblocks, a building's openings show through until the client draws its rooms (within 50 m, or when its doorway check admits the building; `AddLookInStabCells` in `ACETerrainPresenterComponent.cpp`). Left for separate work.
- A cellar or dungeon cell in a landblock that also has buildings keeps the far features on (the `NeedsExteriorTerrain` rule).
- No fade at the cull distance or at the handoff; it would need the client's material builder.
- Single-model stabs (GfxObj ids): not checked whether they get simpler models.
- `personal.FarScenery.Group` stays at 1; groups of 4 x 4 measured about the same.
- Radius 7 and 8 are over the 0.5 ms target in forest (0.58 and 0.67 ms at Sawato).

## 6. Far terrain rooms

| | |
|---|---|
| Merged | 2026-11-15, client v157, commit 9157eec40. Built in stages from 2026-11-14 to 2026-11-15 |
| Changed | 2026-12-21 by section 19: 8 landblocks whatever the objects radius is, every room behind an opening, made one piece an update, not before the building is drawn, and the fog by day follows the drawn fog |
| Setting | Check box `Far Terrain Rooms` (option row `PersonalFarWindows`), off by default, under `Hide Far Terrain with Fog`, saves and applies at once. Needs Far Terrain Objects |
| Also changed | Far scenery no longer draws grey panels in building openings: with the check box off, far buildings have open openings, as in Thwargle's client |

### What it does

Far buildings, out to the ring where far scenery draws buildings (`PersonalFarWindows::OuterRing`: the Far Terrain Objects radius, or the fog ring with Hide Far Terrain with Fog), show the rooms behind every opening that is not a door: the client's own room geometry (walls, floors, ceilings) with its baked light, so lit rooms are seen from far away at night in their own colors. Door openings get a brown panel (55,31,16, 25% at night) until the player is within 96 m and the client draws the room behind (the server sends doors by distance). Close up the client's own rooms take over with no visible change.

### Files

All own, in `Private/Personal` unless noted:

- `PersonalFarWindows.h/.cpp`: kinds of opening (`EKind`, `FOpening`, `KindOf`, `LowestOpening`), the door rule (`FDoorRule`, `IsDoorSize`, `IsDoorStart`), the panel show rule (`ShowPanel`, `DoorInReach`), `OuterRing`, `IsPrepared`, `NightAmount`, `DimLevel`, `TestColor`, `IsOn` (cvar `personal.FarWindows.Draw`, -1 follows the check box). Cvars `.Kinds`, `.LogRooms`, `.DoorDistance`, `.DoorColor`.
- `PersonalFarRooms.h/.cpp`: far-room rules: `GetsRooms` (every kind but Door), `AddRooms` (room behind plus the portal's stab list), `IsWanted`, `ShowRooms`, `RoomFog` and `FogStep`, `LiftOffset`. Cvars `personal.FarWindows.Rooms` (-1 follows Draw), `.RoomsBudgetMs`, `.RoomFogNear` (200 m), `.RoomFogFar` (600 m), `.RoomLift` (3 cm), `.RoomsAlways`, `.LogFlicker`.
- `PersonalFarRoomsMeshes.h/.cpp`: own DAT handles and room builder for workers (`Open`), `Build` (a building's far rooms merged, one section per surface, sharing key), `MakeStaticMesh` (the client's room materials, baked light as vertex colors), `ApplyDoorShading` (the client's per-room doorway darkening).
- `PersonalFarRoomComponent.h/.cpp`: `UPersonalFarRoomComponent`, a static mesh component whose scene proxy cannot be occluded (UE 5.8 has no such switch on a static mesh component).
- `PersonalFarWindowsOverrides.h/.cpp`: overrides per building type and opening order (`door`, `open`, `rule`), one-building lines win; the shipped list is read first, the file `Unreal/Saved/Personal/FarWindowsOverrides.txt` adds and wins.
- `PersonalFarWindowsSubsystem.h/.cpp`: `UPersonalFarWindowsSubsystem` (world subsystem, 0.1 s timer, per-frame tick after the terrain presenter): door and test panels (`Stream`, `BuildBlock`, `ApplyShown`, `ApplyLook`), far rooms (`StreamRooms`, `ApplyRoomsShown`, `UpdateRoomFog`, `UpdateRoomLift`, `PruneRoomMeshes`), `personal.FarWindows.Mark door|open|clear`.
- `PersonalFarSceneryMeshes.h/.cpp` (changed): `OpeningKinds`, `MakePanelMesh` (one mesh per opening, sections per kind), `MakePanelMaterial`, `SetPanelColor`. `PersonalFarScenerySubsystem` (changed): panels removed.
- `Unreal/Plugins/ACEClient/Data/Personal/FarWindowsOverrides.txt`: the shipped overrides (21 lines, marked in game).
- Tests `Private/Tests/Personal/PersonalFarWindowsTests.cpp`: `ACE.Personal.FarWindows.Survey` (writes `Unreal/Saved/Personal/FarWindowsSurvey.txt`), `.Rules`, `.Draw`, `.Rooms`, `.RoomsMatch` (`-RenderOffscreen`), `.RoomsRules`, `.RoomsDraw`.
- T edits, one line each, marked `// personal: far-windows`: `Public/ACERuntimeOptions.h` line 39 (option row), `Private/UI/ACEVideoSettingsWidget.cpp` line 153 (check box), `ACEClient.Build.cs` line 57 (stages `Unreal/Plugins/ACEClient/Data/Personal`).

### How it works

- Kinds: an opening polygon of the building's setup (`Part.Portals`) in its building's own space. Door: in a wall, 2.2 to 2.8 m tall, 1.1 to 2.3 m wide or a double door 3.0 or 4.0 m (sizes to 0.1 m, 6 cm slack), starting within 0.5 m of the building's lowest opening or at least 2.5 m above it. Everything else (windows, open entrances, floor and roof openings, over 12 m2) gets far rooms. Overrides change a kind per type and opening order.
- Far rooms: per landblock, the rooms are found on the game thread, built on a worker one landblock at a time, and made into a static mesh on the game thread within `RoomsBudgetMs`. One `UPersonalFarRoomComponent` per building, lighting channel 1 only (the sun is on channel 0, as for the client's rooms), no collision, no shadow, the far building's cull distance. Meshes shared by `FBuilt::Key`, pruned when no building draws them.
- Show rule: shown in rings 2 and up; in rings 0 and 1 while the client does not draw one of the rooms directly behind the building's openings (`IsWorldCellVisible`); hidden for the building the player is in.
- Day fog: the client's room material has `FogAmount` 0; a far room takes `FogAmount` = (1 - night) x smoothstep(200 m, 600 m, distance), in steps of 0.04, on own copies of the client's instances, so it blends with its fogged walls by day; none at night.
- Lift: far rooms stand 3 cm higher than the client's rooms, so the floor does not depth-fight the ground seen through a doorway from far away (1 cm already stopped it in game).
- Test colors (`Kinds 1`): a panel in every opening, doors red, the rest green, always shown; made while on.

### Checked

- Offscreen (`RoomsMatch`, Holtburg): far rooms equal the client's rooms in place (0.000 cm) and in every pixel (none differs by more than 0.01, day and night, with the doorway shading).
- Tests 19 of 19, and 11 of 11 with `-RenderOffscreen` (2026-11-15).
- In game (2026-11-15): Holtburg, Shoushi (night and day), Yaraq, Asheron's Castle, the Marketplace and other towns; day fog blends in; roof openings show their rooms and light; no flicker zoomed out, by day, at night and in fog; no line of color at doors; the check box switches far rooms and door panels live.

### Baseline

Night, Rainy, 2026-11-15. Frame times from `personal.FarScenery.LogFrameRate`, off and on in one session. Measured on a packaged build of the feature branch with the same code as 9157eec40.

| Spot | Client and commit | Before | After | Memory | Notes |
|---|---|---|---|---|---|
| Holtburg A8B6, defaults (Far Terrain 43, objects 6), standing still | v157, 9157eec40 | 4.92 ms (203.1 FPS) | 4.92 ms (203.3 FPS) | Two fresh starts at A8B7: off 2,640 MB system, 3,743 MB video; on 2,600 MB, 3,606 MB. Cost below the difference between sessions | 39 buildings, 299 rooms, 5,517 triangles, 56 door panels |
| Holtburg A8B6, objects radius 8 | v157, 9157eec40 | 5.06 ms | 5.08 ms | not measured | 53 buildings, 403 rooms, 7,542 triangles, 75 door panels |
| Shoushi D953, defaults, standing still | v157, 9157eec40 | 5.86 ms (170.6 FPS) | 5.86 ms | not measured | 34 buildings, 376 rooms, 7,727 triangles, 72 door panels |

### What differs from the first design

- The first design put lit panels in the openings, with near and far fades. In game the panels never matched the client's rooms from far to near, so they were replaced by far rooms. Panels are kept only for doors.
- Doors by size needed overrides: the rule cannot tell an open doorway from one with a door (21 overrides marked in game).
- The flicker (zoomed out, at one angle) was depth fighting of the far room's floor with the ground, found from a recording read frame by frame; the occlusion fix (`UPersonalFarRoomComponent`) was built first and kept.
- A visibility cut and light cards were not needed.

### Depends on (Thwargle's code)

`FACEEnvCellMeshBuilder::BuildEnvCell`, `FACEBuiltEnvCellMesh`, `GetOrCreateEnvCellMaterial`, `FACEDatLandblockBuilding::Portals` (`OtherCellId`, stab list), `FACEBuiltSetupPart::Portals`, `IsWorldCellVisible`, `FindBuildingInfoIndexForIndoorCell`, `GetLandblockInfo`, `FindSetupMesh`/`RequestSetupMesh`, `GetWorldFogEndCm`, the room material `M_ACEEnvCell_v3` (`FogAmount`, `Door0/Door1/Normal0/Normal1`), lighting channel 1 for rooms (`ACEEnvCellActor.cpp`), and everything far scenery depends on.

### For later features

- `personal.FarWindows.Mark` writes overrides for the opening under the center of the screen and groups the parts of a split doorway.
- The internal names still say "far windows" (`personal.FarWindows.*`, `PersonalFarWindows*`).

### Open

- Objects inside rooms (a lamp on a sill) appear only at the handoff.
- A door type with a door in one town and none in another needs a one-building override line (supported in the file, not by Mark).
- Far rooms stop where far scenery stops drawing buildings (the Far Terrain Objects radius).
- Not checked in game: Sunny and Clear weather by day.

## 7. Development Dashboard

| | |
|---|---|
| Merged | 2026-11-19, client v161, in the commit that added this section (on top of 44e788eb5). Built in five stages on 2026-11-19 |
| Setting | Bundled companion plugin `devdash` (`Development Dashboard`, short name `DEV`), off until enabled in Manage Plugins. No option in the options window |
| Permissions | `ui`, `dev_tools` (new), `say`, `state`, `chat`; snapshot fields `position` and `chat_events`; one chat subscription |

### What it does

A window with tabs for testing the fork's features in game without the console:

- `Far Terrain`, `Far Scenery`, `Far Rooms`: check boxes, sliders and selects for the `personal.` console variables of the far features, each with the variable's help text as its tooltip. A variable the client does not have is shown disabled. Changes apply at once. `Reset tab` puts the tab's variables back to the defaults the client reports. `Far Rooms` also has `Mark door`, `Mark open` and `Clear mark` (`personal.FarWindows.Mark`). Below the tabs: `Log frame rate` (`personal.FarScenery.LogFrameRate`). These values are not saved: they last as long as the client runs.
- `Fog`, `Lighting`, `Shadows`, `Performance`: placeholders for later features.
- `Admin`: server admin commands for a character that is an admin on the server (the server refuses them otherwise; the tab says so at the top). Sky: weather buttons `Clear`, `Sunny`, `Cloudy`, `Rainy`, `Storm` (`@weather passing`), time buttons `Dawn`, `Day`, `Dusk`, `Night`, `Timelapse speed` with `Start timelapse` and `Stop timelapse`, `Sky status`, `Reset sky` (these need the server mod `LocalSkyPreview`). Saved locations: `Save location` keeps the character's cell and position under a name (at most 50, per character and server, kept across logins); `Go` sends `@teleloc 0x<cell> <x> <y> <z>`; `Delete`; `Home`, `My location`. Points of interest: `Place` with `Go to place` (`@telepoi <place>`), up to six matching place names as buttons while typing, and map coordinates such as `83.0S, 93.2E` (`@tele 83.0S 93.2E`); `List places`. Character: `God mode`, `Normal mode`, `Heal`, `Buff`, check boxes `Attackable` and `Cloaked`. Targets: `Smite target`.

### Files

- `Unreal/Plugins/ACEClient/ClientMods/devdash/plugin.json` and `main.lua`: the plugin. Bundled plugins are already staged for packaging (`ACEClient.Build.cs`, `ClientMods/...`), so it is inside the pak.
- `Private/Personal/PersonalDevService.h/.cpp`: the plugin service `dev`, `PersonalDevService::Handle`, called like the client's `content` service.
- Tests `Private/Tests/Personal/PersonalDevServiceTests.cpp` (`ACE.Personal.DevService`), `PersonalDevDashboardTests.cpp` (`ACE.Personal.DevDashboard`), `PersonalDevDashboardLayoutTests.cpp` (`ACE.Personal.DevDashboardLayout`, `-RenderOffscreen`).
- T edits, marked `// personal: dev-dashboard`:
  - `Private/Mods/ACEPluginSubsystem.cpp` lines 457 and 462: `dev_tools` is a valid permission, also for companion plugins.
  - `Private/Mods/ACEPluginPublicAPI.cpp` line 7 (include), 309 (service `dev` needs `dev_tools`), 315 (the call to `PersonalDevService::Handle`).
  - `Private/Mods/ACEPluginCompanionPanel.cpp` line 169: row option `valign` (`"top"`, `"bottom"`, anything else center as before), so the bottoms of an input or select and the buttons beside it line up. Not in the plugin API documents.

### Service `dev`

Permission `dev_tools`. Only console objects whose names start with `personal.`. Results arrive like those of the other services (`{type="result",id,ok,error,...}`).

- `list`: every `personal.` variable and command, sorted: `name`, `kind` (`variable` or `command`), `help`, and for variables `type` (`bool`, `int`, `float`, `string`), `value`, `default` (as a string), `read_only`.
- `get`: `names` (at most 128) gives `values`.
- `set`: `values` (name to value, at most 128) sets all of them or none, as the console does (`ECVF_SetByConsole`), and returns the new `values`.
- `run`: `text`, one `personal.` command with its arguments (for example `personal.FarWindows.Mark door`), run on the command object itself, so no second command can follow; returns `command` and `output`.

### How it works

- The variable tabs read `list` at start and send all changes of one callback in one `set`. A request refused by the service rate limit is sent again.
- Admin commands go through the `chat` service (permission `say`), one per second from a queue; the status line shows the last command sent or a refusal. They are sent with `@`: the ACE server runs a Talk line as a command only when it starts with `@`, and the chat service sends the text as given (the client's chat box turns `/` into `@` itself).
- Saved locations are kept with `state`. `position` has no heading, so `Go` sends no rotation and the character faces north.
- Place names come from the server's reply to `@telepoi list` (`All POIs: <name>, ...`), read through a chat subscription for that line only. The plugin asks for it once, at the first typing in `Place`. A picked name replaces the `Place` input with a new one (new ID), because the panel does not change the text of an input that has focus; `Name` is cleared the same way after a save.
- Layout: the panel insets row children by 3 px, so every control is in a row, sections have padding 7, `Reset tab` and `Log frame rate` take a third of a row each, and the row of `Log frame rate` has padding 8. Then all controls of a tab start at the same left edge. A section inside a row would pass the limit of 12 nesting levels for plugin output.

### Tests

- `ACE.Personal.DevService`: refusals outside `personal.`, `set` then `get`, `run`, and no access without `dev_tools`.
- `ACE.Personal.DevDashboard`: runs `main.lua` in the plugin VM against the service: start, disabled variables, one `set` per callback, rate-limit retry, Reset tab, the Admin commands, sends one second apart, a refused send, saved locations across a plugin restart, the weather and time buttons, place suggestions, coordinates, and the UI limits (130 controls of 256, at most 8 levels).
- `ACE.Personal.DevDashboardLayout`: draws each tab in the real companion panel offscreen at plugin text scale 1 and 1.5 and checks that the left edges line up (15 px on every tab, 25 px inside the Admin sections), that `Reset tab` is one line high, and that the bottoms in the `Location`, `Name` and `Place` rows match; and that a row without `valign` stays centered.

### Checked

In game on a local ACE server with an admin character (2026-11-19): every tab and control, test colors, Mark, Reset tab, the Admin commands, saved locations outdoors and in a dungeon and after a client restart, place suggestions, coordinates, and the layout at a larger plugin text scale.

### Baseline

Not measured: the plugin is off until enabled, and when running it only reads and sets console variables.

### Depends on (Thwargle's code)

The Lua plugin host (companion plugins, `ApplyPluginServices`, the `chat` service, `state`, chat subscriptions, `snapshot_fields`), the companion panel (`ACEPluginCompanionPanel.cpp`), and the `personal.` console variables of the features above. On the server: `teleloc`, `telepoi`, `tele`, `home`, `myloc`, `god`, `ungod`, `heal`, `buff`, `attackable`, `cloak`, `smite`, and `LocalSkyPreview` for the sky.

### For later features

- Each later feature adds its controls to its own tab (`Fog`, `Lighting`, `Shadows`, `Performance`) in `main.lua`; the service needs no change for new `personal.` variables.

## 8. Max Fog Distance

| | |
|---|---|
| Merged | 2026-11-19, client v161, in the commit that added this section |
| Setting | Slider `Max Fog Distance` (`PersonalMaxFogDistance`), 5 to 43 landblocks, default 11, with its number under it, below `Far Terrain Objects Radius`. 43 is no limit. Applied with Apply; Defaults and Reset include it |
| Needs | `Far Terrain` on. With the far terrain off, the fog is as the client sets it |

### What it does

With the far terrain on, the client's fog reaches much further in clear weather (up to 4 times the DAT distance, out to the far terrain's edge), so the land past the far terrain objects is visible and empty. `Max Fog Distance` caps the fog end at that many landblocks (x 192 m) in every weather and at every time of day. Below 43 it also:

- starts the fog at 3 landblocks in Clear and Sunny weather by day, blending to the client's own start through dusk and back through dawn;
- draws the fog at 73 % strength (the shared fog amount is 0.73), so some of the distant land shows through instead of one flat fog color;
- stops the far terrain textures at the limit, with flat colors past it, where the ground is fully fogged.

With `Far Terrain Horizon` on, the horizon band (the fog color below and just above eye level) is drawn at 73 % opacity, so the horizon line shows through the haze. At 43 with `Far Terrain Horizon` off, everything is as in v161.

### Files

- `Private/Personal/PersonalFog.h/.cpp`, namespace `PersonalFog`:
  - Constants: `NoLimit` 43, `LimitedStartClearLandblocks` 3, `LimitedFogAmount` 0.73, `HorizonOpacityWithFarHorizon` 0.73.
  - `MaxLandblocks()` (the option, rounded), `IsLimited()` (below 43).
  - `LimitEnd(End, Coverage, Max)`: the fog end, at most the far terrain's coverage from the camera, and below 43 at most `Max x 192 m`.
  - `StartCm(ClientStart, End, bClearForecast, NightAmount, StartClear, WorldScale)`: the clear-weather start by day, the client's start at night, blended by the night amount, always below the end.
  - Wrappers used by the sky: `LimitFogEnd`, `FogStartCm`, `FogAmount`, `HorizonOpacity`.
  - `TextureRings(Max)` and `TextureCells(Center, Rings)` for the far terrain textures.
- Test `Private/Tests/Personal/PersonalFogTests.cpp` (`ACE.Personal.Fog.Limit`).
- T edits, marked `// personal: fog-distance` (line numbers at the merge):
  - `Public/ACERuntimeOptions.h` line 37: the option row `{PersonalMaxFogDistance, "Max Fog Distance", 11, 5, 43}`.
  - `Private/UI/ACEVideoSettingsWidget.cpp` lines 221 and 222: the slider (step 1) and its number in landblocks.
  - `Private/ACESkyDomeActor.cpp` line 35 (include); in `UpdateFog`: 1387 `End = PersonalFog::LimitFogEnd(...)` just before the editor fog clamp, 1390 the fog start (`MinCm`, Thwargle's expression passed through `FogStartCm`), 1393 the fog amount passed to `SetWorldDistanceFog` (was 1), 1402 the horizon band's `OpacityMul`.
  - `Private/Personal/PersonalFarTerrainSubsystem.cpp` lines 5 (include), 392 (`FogRings`), 394 (rebuild when the rings change), 400 (`RequestedFogRings`), 403 (the rings passed to the worker), 409 (`DetailCells = PersonalFog::TextureCells(...)`); `.h` line 79 (`RequestedFogRings`).
  - `Private/Tests/ACELegionsSkyTests.cpp` lines 46 and 47: the test runs with `Max Fog Distance` 43 and `Far Terrain Horizon` off, and puts the saved values back.

### How it works

- `UpdateFog` runs at 10 Hz. The fog rules act only when the far terrain is drawn (`FarRadius > 0`); the band opacity follows `PersonalSkyHorizon::IsEnabled()` (the check box and the far terrain on).
- The forecast test is the client's own (`Clear` or `Sunny`). The night amount is the one the far terrain rooms use (`PersonalFarWindows::NightAmount` of the client's day fraction: 0 by day, rising from 0.84 to 0.96 of the day, falling from 0.16 to 0.27).
- The fog amount goes to the shared fog parameter collection. Every material with world fog multiplies its own `FogAmount` by it: the loaded terrain, the far terrain, scenery and objects, buildings, far scenery and the far rooms. Materials without fog (rooms indoors, particles, the sky) keep their own 0.
- The band opacity uses the band material's existing `OpacityMul` parameter (default 1); no material changed.
- Texture rings: `Clamp(Max + 1, 1, 14)`, so 6 at 5, 12 at the default 11, and 14 (the whole texture area) from 13 up. The texture itself (4096 x 4096) is unchanged. The subsystem builds the shell again when the rings change.

### Tests

`ACE.Personal.Fog.Limit` uses a settings file of its own, so the developer's options are never read or written: the option row (default 11, 5 to 43, values raised or limited to the range); the constants; the fog end (unchanged at 43, also at a far terrain radius of 96; capped at 11, 5 and 42; unchanged when the limit is above it; never past the coverage; unchanged with the far terrain off); the fog start (clear weather by day only, not in Rainy, not at night, half at dusk, always below the end); the wrappers at 43 and at 11 and with the far terrain off; the band opacity without and with `Far Terrain Horizon`; the texture rings and cells. The sky tests (`ACE.RetailParity.Weather`, `.NetworkWeather`, `ACE.Graphics.LegionsSkyImport`, `ACE.RetailParity.FogColorProbe`) pass unchanged.

### Checked

In game on a local ACE server (2026-11-19): clear, sunny, rainy and stormy weather by day, at dusk, at night and through a dusk timelapse; the fog limit with the far objects radius at 8 and 10; no line where the far terrain textures stop.

### Baseline

Not measured. Frame rate was fine in game at the limit and at 43.

### What differs from the first design

- The range is 5 to 43 with the default 11 (first 3 to 43, default 43), after testing.
- 43 is no limit, so the look at 43 is v161's at every far terrain radius.
- The fog start, strength and band opacity were found in game with test controls, which were removed after the values were chosen.

### Depends on (Thwargle's code)

`AACESkyDomeActor::UpdateFog` (its fog end, start, the `SetWorldDistanceFog` amount and the horizon band material), the shared fog collection and the fog graph of the client's materials (`WireRetailDistanceFog`), `UPersonalFarTerrainSubsystem::FogCoverageDistanceCm` and `VisibleRadius`, `GetGameDayFraction`, and the far terrain textures (`PersonalFarTerrainDetail::MeshCells`).

## 9. Fog colors by weather

| | |
|---|---|
| Merged | 2026-11-22, client v163, in the commit that added this section |
| Settings | Check box `Fog Colors by Weather` (`PersonalFogColor`), off by default, right under `Use imported AC2 sky`. Slider `Fog Color Saturation` (`PersonalFogColorSaturation`), 0 to 1.5 in steps of 0.05, default 0.35, with its value under it (`0.35`), right under the check box. Both applied with Apply; Defaults and Reset include them |
| Needs | `Use imported AC2 sky` on. With the classic sky, the fog is as the client sets it |

### What it does

With the imported AC2 sky, the client takes its fog color from one AC2 record, the clear day, so every sunrise and sunset has the same color; only overcast and rain move it toward the AC2 shower colors. With `Fog Colors by Weather` on, the fog through the sunrise and sunset windows takes its colors from the server's weather (the day group's name: Clear, Sunny, Cloudy, Rainy), with a small change from one day to the next. The sky just above the land (the horizon band) gets its own color from the same table. Outside the two windows, and with the option off, the fog is the AC2 color.

The AC1 day groups cannot give this themselves: their 20 groups have only three fog color curves, and all of them are the same at sunrise and at the sunset peak. All groups also share the same twilight bounds, so the AC2 color is the same in every group at every time.

### Defaults

- Atmospheric tables per weather: Clear `Clear sky`, Sunny `Hazy`, Cloudy `Foggy`, Rainy `Overcast and rainy`; land fog in the `Horizon` column; table brightness not used.
- Separate horizon band on, in the `Mid-sky` column.
- Sunrise and sunset brightness: Clear 0.85 and 0.8, Sunny 0.9 and 0.85, Cloudy 0.85 and 0.8, Rainy 0.75 and 0.75.
- Saturation from the option (0.35), strength 1, window 1.5, storm fade 0.35, day variation 0.5.

### Files

- `Private/Personal/PersonalFogColor.h/.cpp`, namespace `PersonalFogColor`:
  - `OptionKey`, `SaturationOptionKey`, `IsOn()`, `SaturationInUse()`.
  - Weather: `WeatherOf(DayName)`, `WeatherName`.
  - Set A, the palettes: `Palette(Preset)` (four palettes of five colors), `PresetName`, `Ramp`, `RampColor`.
  - Set B, the atmospheric tables: `TableColor`, `TableColumn`, `PhaseCount`, `TableName`, `ColumnName`, `TableRamp`.
  - `Window`, `Position`, `Weight`, `StormFactor`, `ToHSV`, `LerpHue`, `Recolor`.
  - Day to day: `DayOffsets(DayNumber)`, `VaryTarget`, `VaryBright`, constants `MaxHueShift` 20, `MaxSatScale` 0.3, `MaxBrightShift` 0.1.
  - `Apply(...)` (the hook) and `BandColor(FogColor, bImportedVisible)` (the horizon band).
- `Private/Personal/PersonalSliderLabel.h/.cpp`: the value label takes a number of decimals (default 0, as before); the saturation slider shows two.
- Test `Private/Tests/Personal/PersonalFogColorTests.cpp` (`ACE.Personal.FogColor`).
- `ClientMods/devdash/main.lua`: the Development Dashboard's Fog tab (fork only, like the rest of the dashboard), with its tests in `PersonalDevDashboardTests.cpp` and `PersonalDevDashboardLayoutTests.cpp`.
- T edits, marked `// personal: fog-color` (line numbers at the merge):
  - `Public/ACERuntimeOptions.h` lines 29 and 30: the option rows `{PersonalFogColor, "Fog Colors by Weather", 0, 0, 1}` and `{PersonalFogColorSaturation, "Fog Color Saturation", 0.35, 0, 1.5}`.
  - `Private/UI/ACEVideoSettingsWidget.cpp` lines 204 and 205: the check box (in the far terrain check box list, so Apply, Defaults and Reset include it) and the slider with its label.
  - `Private/ACESkyDomeActor.cpp` line 36 (include); in `UpdateImportedSky` line 1067, right after `ImportedSky->Update(...)`: `PersonalFogColor::Apply(*ImportedSky, DayFraction, Twilight, ActiveGroup.DayName, BuiltDayNumber, Frame.Overcast, Frame.Rain)`; in `UpdateFog` line 1402: the horizon band's `FillColor` is `PersonalFogColor::BandColor(FogColor, bImportedVisible)` (was `FogColor`).
  - `Private/Tests/ACELegionsSkyTests.cpp` line 48: `ACE.Graphics.LegionsSkyImport` runs with the option off and puts the saved value back.

### Console variables

All `personal.FogColor.*`, test controls in the dashboard's Fog tab; values are not saved.

- `Draw` (-1 follows the check box, 0 off, 1 on), `Strength` (0 to 1, 1), `Saturation` (-1 follows the option; 0 to 1.5 overrides it for the session), `Window` (0.5 to 2, 1.5), `StormFade` (0 to 1, 0.35).
- `Weather` (-1 follows the server; 0 to 3 forces Clear, Sunny, Cloudy or Rainy colors), `Set` (0 palettes, 1 atmospheric tables, default 1).
- Tables: `Column` (0 horizon, default; 1 mid-sky; 2 zenith), `TableBrightness` (0, default; 1 also moves the brightness toward the table color), `SplitHaze` (1, default: the horizon band takes its own column), `HazeColumn` (1, mid-sky, default).
- Day to day: `Variation` (0 to 1, 0.5), `DayOffset` (whole days added to the server's day, 0; preview only).
- Per weather (`Clear`, `Sunny`, `Cloudy`, `Rainy`): `.Table` (1 to 4), `.SunrisePalette` and `.SunsetPalette` (0 AC2, 1 to 4 the palettes, 5 Custom; Clear 4 and 1, Sunny 1 and 3, Cloudy and Rainy 2 and 2), `.SunriseHue`, `.SunriseSat`, `.SunsetHue`, `.SunsetSat` (for Custom: 15°, 0.45, 20°, 0.70, near the AC2 clear-day colors), `.SunriseBright` and `.SunsetBright` (0.5 to 1.5, defaults above).
- `Current` (read only): weather and its source, day and day offset, color set, table or palettes, band column, saturation and its source, the day's variation, the window weights, rain, overcast and the amount in use.

### How it works

- `UpdateImportedSky` runs the AC2 renderer's `Update`, which sets its `FogColor` and `SkyFogColor` from the AC2 record every call. `Apply` recolors both right after, so the change never builds up, and everything that reads them follows: the world fog and the color-fill backdrop behind the sky. Without the AC2 sky the hook is not reached.
- Windows: sunrise from the twilight bounds X to Y (0.16 to 0.27 of the day), sunset from Z to W (0.84 to 0.96), widened by `Window` around their middles (at 1.5: 0.13 to 0.30 and 0.81 to 0.99). The weight is a plateau: 0 outside, rising to 1 over the first 20 % of the window, back to 0 over the last 20 %.
- Target color: the weather's table placed by time through the window, in the chosen column. Sunset: table 1 golden hour at 0, civil twilight at 0.4, nautical twilight at 0.75, night at 1; tables 2 to 4 dusk at 0, twilight at 0.5, night at 1. Sunrise: table 1 night at 0, blue hour at 0.4, dawn at 1; tables 2 to 4 night at 0, dawn at 1. Table 4's columns run the other way (near ground, mid-distance, distant horizon), so `Horizon` is its distant horizon. With the palettes, the colors are sorted by brightness and spread evenly across the window, the brightest where the AC2 sky is brightest (start of sunset, end of sunrise).
- Recolor: in display sRGB HSV, the hue moves toward the target hue (the short way round) and the saturation toward the target saturation times the saturation in use, both by weight x `Strength` x storm factor. The brightness is the AC2 brightness times the weather's brightness factor for that window, blended by the same amount, so night stays dark and a pale table color does not light up the dusk.
- Storm rule: the amount is multiplied by 1 - Rain x `Storm fade`, so the AC2 storm colors return while rain falls. Overcast is not used: the overcast cloud layer is opaque through most of every Cloudy and Rainy day.
- Day to day: a fixed integer hash of the server's day number (the same on every client) gives three numbers from -1 to 1 for each window. Times `Day variation`, the target hue moves by up to 20°, the target saturation is multiplied by up to 1 ± 0.3, and the brightness factor moves by up to 0.1. The day number changes at day fraction 0, outside both windows at the default `Window`, so no step shows.
- Horizon band: Thwargle's band (`HorizonMid`, a lower half sphere over the AC2 sky that fades out a few degrees above eye level) is colored with the fog color. With the tables and `SplitHaze` on, `Apply` also recolors the AC2 fog color in `HazeColumn` with the same weight, brightness and day offsets, and `BandColor` gives that to the band. Otherwise the band keeps the fog color.

### Tests

`ACE.Personal.FogColor` uses a settings file of its own and puts every `personal.FogColor` variable back: the defaults of all variables; the option rows (off by default; saturation 0.35, 0 to 1.5, right after the check box); weather names; the four palettes and four tables against their hex codes; windows and weights with `Window`; ramp order for both windows and a reversed palette; the short way round the hue wheel; recolor at amount 0 and with brightness factors and table values; the storm rule (rain only); table phases in time order in both windows and columns, table 4's reversed columns; `Apply` off, with `Draw` 0, preset AC2 and an unknown weather (no change); palettes, forced weather, custom colors, saturation, brightness per weather and window; the horizon band with the split on and off, every column, clamped values and set A; the saturation option and its dashboard override; the day offsets (range, the same for the same day, variation 0 leaves everything as it is, limits at 1, hue wrap), and the same offsets for fog and band; the slider label's decimals. `ACE.Personal.DevDashboard` and `.DevDashboardLayout` cover the Fog tab (controls, defaults, which controls show for each color set and weather, the saturation override and `Reset tab`). `ACE.RetailParity.Weather`, `.NetworkWeather`, `.FogColorProbe` and `ACE.Graphics.LegionsSkyImport` pass unchanged.

### Checked

In game on a local ACE server (2026-11-20 to 2026-11-22), with the dashboard's Fog tab: each weather at dawn and dusk, both color sets, the horizon band on and off, and the day-to-day change with `Preview day` and a timelapse. The defaults were set from these checks.

### Baseline

Not measured. The feature adds a few color operations per frame with the AC2 sky.

### What differs from the first design

- Both color sets were built to compare in game. The atmospheric tables became the default; the palettes stay as a choice in the dashboard.
- The storm rule first used max(overcast, rain). Since the overcast layer is opaque from 0.02 to 0.96 of every Cloudy and Rainy day, this turned the colors off on those days. It now uses falling rain only, with `Storm fade`.
- The second column first colored the renderer's sky fog color. That drives a backdrop the AC2 dome hides, so nothing changed on screen. It now colors the horizon band.
- The saturation started as a dashboard value; it is now an option (`Fog Color Saturation`), which the dashboard can override for the session.
- Brightness was one factor (1, then 0.9 for every weather); it is now set per weather and window.
- The day-to-day change (a second stage) was added after the per-weather colors had been checked in game.

### Depends on (Thwargle's code)

`AACESkyDomeActor::UpdateImportedSky` (the renderer's `Update`, `Twilight`, `ActiveGroup.DayName`, `BuiltDayNumber`, `Frame.Overcast` and `Frame.Rain`), `FACELegionsSkyRenderer::FogColor` and `SkyFogColor`, `AACESkyDomeActor::UpdateFog` (the horizon band `HorizonMid` and its `FillColor`, `bImportedVisible`), the options window's far terrain check box list, and `UPersonalSliderLabel`.

## 10. Smooth light direction

| | |
|---|---|
| Merged | 2026-11-22, client v163, in the commit that added this section |
| Setting | None in the options window. On by default; test controls in the Development Dashboard's Lighting tab |
| Needs | `Use imported AC2 sky` on. The classic sky is not changed |

### What it does

With the AC2 sky, the client takes the light from the sun if it is above the horizon, else the large moon if it is, else the AC1 key direction. So the light turned in one frame when a body crossed the horizon, and the AC1 keys turn the heading from 270° to 90° at midnight through 180° within 0.001 of a day. In a timelapse, lit and dark slopes swapped at the moonset (a 161° turn) and at midnight (180°). Now the light turns gradually, from the time of day only, so a timelapse, `/time set` and normal play give the same light at the same moment. The largest turn per 0.0005 of a day is 5.4° (was 161°), in all 20 day groups. The light's strength and color are not changed.

### Files

- `Private/Personal/PersonalLightDirection.h/.cpp`, namespace `PersonalLightDirection`:
  - Constants `VerticalTurnDegrees` 90, `SharpTurnDegrees` 90.
  - `IsOn()`, `HorizonFade()` (5 to 45), `NightTurn()` (0.01 to 0.25).
  - `TurnWindows(Keys, TurnLength)`, `ClientKeyAngles`, `AnglesToDirection`, `KeyDirection` (the AC1 key direction with sharp turns spread).
  - `Weight(Body, FadeDegrees)`, `Turn(From, To, T)`, `Direction(KeyDir, Moon, Sun, FadeDegrees)`, `ElevationBearing`.
  - `Apply(Sky, Frame, Keys, DayFraction)`.
- Test `Private/Tests/Personal/PersonalLightDirectionTests.cpp` (`ACE.Personal.LightDirection`).
- `ClientMods/devdash/main.lua`: the dashboard's Lighting tab (fork only).
- T edits, marked `// personal: light-direction` (line numbers at the merge): `Private/ACESkyDomeActor.cpp` line 37 (include) and line 1068 in `UpdateImportedSky`, right after the fog color line: `PersonalLightDirection::Apply(*ImportedSky, Frame, ActiveGroup.TimesOfDay, DayFraction)`.

### Console variables

`personal.LightDir.Smooth` (1; 0 is the client's direction), `.HorizonFade` (20°), `.NightTurn` (0.1 of a day), `.Current` (read only: the moon and sun weights, the light's elevation and bearing). Dashboard Lighting tab: `Smooth light direction`, `Horizon fade`, `Night turn`, a status line and `Reset tab`.

### How it works

- Night turn: the AC1 key direction keeps the client's keys, but where two neighboring keys turn the heading by 90° or more in a span shorter than `Night turn`, the turn is spread evenly over `Night turn`, centered on that span, in the same direction as the client turns (through the south at midnight). The elevation stays as the keys give it (0.9° up at midnight), so night stays as dark as before.
- Sun and moon: each one's weight rises from 0 at the horizon to 1 at `Horizon fade` degrees up (smoothstep, times its opacity). The light turns from the AC1 key direction toward the moon by the moon's weight, then toward the sun by the sun's weight.
- Turning: along the shortest arc when the two directions are up to 90° apart, and about the vertical axis (bearing the short way round, elevation in a straight line) when they are further apart. A weighted sum would put the light straight overhead when two directions are far apart (a flash on flat ground); the shortest arc alone would lift the moonset turn (the moon low in the WNW, the AC1 key 11.6° up in the east) to 53° up. With the vertical-axis turn the light stays low and passes through the north.
- `Apply` sets the renderer's `Current.Direction`, which the client's light update then uses.

### Tests

`ACE.Personal.LightDirection` uses a settings file of its own and puts the `personal.LightDir` variables back: defaults and clamps; the weight (0 without opacity, smoothstep, opacity); the turn (shortest arc up to 90°, about the vertical axis beyond, the moonset case stays low); then with the AC1 keys from the DAT files and the sun and moon on their measured AC2 paths, for all 20 day groups every 0.0005 of a day: the night turn windows do not overlap, the largest turn per step is under 6° (the client's is logged), halfway through the night turn the light is in the south at the keys' height, from the moon's last full-weight moment to the AC1 key the light stays below 30° up, away from the handoffs the light is the client's, and with `Smooth` 0 it is exactly the client's; `Current`. `ACE.Graphics.LegionsSkyImport` passes unchanged with the smoothing on.

### Checked

In game on a local ACE server (2026-11-22): a timelapse with the AC2 sky through moonset, sunrise, sunset and midnight.

### Baseline

Not measured. The feature adds a few vector operations per frame with the AC2 sky.

### What differs from the first design

- The vertical-axis turn first applied only above 178°, for directions almost opposite. At the moonset that lifted the light to 53° up; it now applies above 90°, which keeps the light at or below 19° there.

### Depends on (Thwargle's code)

`AACESkyDomeActor::UpdateImportedSky` (`Frame` with the sun and moon and their opacities, `ActiveGroup.TimesOfDay`), the AC1 key bracketing and heading lerp it uses (`BracketTimeOfDay`), and `FACELegionsSkyRenderer::Current.Direction`.

## 11. macOS build

| | |
|---|---|
| Merged | 2026-11-22, client v163, in the commit that added this section |
| Setting | None |
| Contributed | By advis61, pull request https://github.com/gvbz/ACE/pull/1 (one commit, 401fb04a) |

### What it does

The client compiles on macOS with Unreal Engine 5.8 (not tried on 5.9). On macOS the launcher saves profiles the way the client already does on Linux: one profile file that only the user's account can read, with password saving off by default, and the DAT files in the app's own saved-data folder. It reuses Thwargle's Linux profile code; no new code path was written. Windows, Android and Linux behave as before.

### Files

All are Thwargle's files. The edits are not marked `// personal:`; this list records them instead.

- `Private/ACELoginSettings.cpp`: the Linux branches (POSIX includes, opt-in password saving, owner-only file created before any data is written, passwords dropped on load when saving is off) also cover macOS.
- `Private/ACELoginSettings.h`: the comment on `Load` names the Linux and macOS profile file.
- `Public/ACELoginProfile.h`: the comment on `bSavePasswordsLocally` names Linux and macOS.
- `Private/ACELoginLobby.cpp`: the Linux launcher text and the `Remember passwords on this device (unencrypted)` check box also show on macOS; the DAT and account hints are reworded without "Linux"; the app DAT folder is the default on macOS.
- `Private/ACEDatSubsystem.cpp`: macOS reads the DAT files from the app's saved-data `DAT` folder, as Linux and Android do.
- `Private/Mods/ACEPluginPresentation.cpp`: the local helper `Value` is renamed `PresentationValue` (Clang on macOS reports it as shadowing).
- `ACEWorldBakeDatTools/Private/ACEWorldBakeDatTools.cpp`: two unreachable `break` lines after `return` removed.
- `ACEWorldBakeDatTools/Public/ACEWorldBakeDatTools.h`: forward declaration `class UTexture2D;`.
- `Private/Tests/ACELauncherTests.cpp`: the Linux blocks also cover macOS; their labels say "Local" instead of "Linux".
- `Private/Tests/ACELoginAndTextLifetimeTests.cpp`: the same for the login settings test.

### Tests

Built on macOS by advis61 (Sequoia 15.8.3, Xcode 26.1.1, Unreal Engine 5.8 Mac Development Editor), with four tests run there.

On Windows (2026-11-22, client v163): the editor builds. `ACE.Launcher.DirectoryAndProfiles`, `ACE.Launcher.ResponsiveUI`, `ACE.RetailParity.LocalLoginSettings` and `ACE.RetailParity.TextLifetime` pass with `-RenderOffscreen`; `ACE.Launcher.ViewportPlacement` passes in the launched client (`-game`). The usual sets pass: `ACE.Personal` with `ACE.RetailParity.CameraAndEdges` (26 of 26, `-nullrhi`), `ACE.Personal` with the weather, sky, display and fog tests (30 of 30, `-RenderOffscreen`), and `ACE.Plugins` 95 of 97 (`Decisions` and `EquipmentBuffCycle` failed before this change too).

### Checked

No in-game check: every behavior change is inside a Linux or macOS `#if`, and the rename and the removed `break` lines change nothing at runtime, so Windows is unchanged.

### Depends on (Thwargle's code)

The Linux profile code in `ACELoginSettings.cpp` and `ACELoginLobby.cpp`, and the Android and Linux DAT folder in `UACEDatSubsystem::Initialize`.

## 12. AC++

| | |
|---|---|
| Merged | 2026-12-12, client v179, in the commit that added this section |
| Changed | 2026-12-24, client v187: no `Pin` on main menu windows, Quick-show always has a key, small fixes ("Interface fixes" below) |
| Setting | The `AC++` entry in Manage Plugins (on for a new player). `Interface Scale` on the Settings, Game Play page (80 to 120 %) |
| Needs | Nothing else. Turning it off brings back the retail windows and the plugins it turned off |

### What it does

A new look and new windows for the whole game screen, drawn by the fork's own code in place of the client's retail windows. It is a built-in entry of the client's plugin list, `AC++`: while it is on, its own key set is active, the retail windows it replaces are hidden, and Thwargle's Waypoint, Action Deck and Third Eye plugins (and a Global Inventory plugin, if one is installed) are off, because the new windows take over their functions. Turning it off is the reverse, and each plugin returns to the state it had before. The switch waits while a vendor, trade, loot or salvage window is open. The chat system, the game's rules and the server messages stay the client's; the new windows read the client's state and call its own actions.

### Main parts

- Main menu window: one window with a row of sections and a row of pages: Backpack; Community (Allegiance, Fellowship, Friends, Squelch); Spells (Spellbook, Components); Character (Attributes, Skills, Titles, Information, Cantrips, Luminance); Quests (Contracts, Journal, Books); World (Map, Atlas, House); Settings (Game Play, Character, Chat, Config, Keybinds). Each section has a key; Shift and click opens a section in a second window. Windows can be moved, resized and snapped to each other. The Shortcut Menu and the plugin bar can be pinned (their head and frame hide).
- Backpack and the main pack's window: the Backpack page with the character model, the equipment slots and the packs; the main pack's window shows the main pack, or a side pack picked in its row of packs in the main pack's place (side packs have no windows of their own). Inventory sort, pack names, item counts and a split window for stacks.
- Shortcut Menu and Auxiliary Menu: the Shortcut Menu is a bar of 12 slots in 1 to 4 rows and 8 pages, for items, spells, attacks, target self and macros, kept per server and character. The Auxiliary Menu shows the server's shortcuts 1 to 16. A macro window edits macros with the Action Deck's command syntax and assigns functions to slots: Auto Buff (casts the character's own buffs by itself, with a list of added spells and items), Health, Stamina and Mana Recovery, Summon (a list of summoning essences with Autocast and Autofill Spirit), Auto Combine of partial stacks, ammunition for missile weapons, and Find Target, which watches for named objects as Third Eye does.
- Chat: a main chat window and chat windows 1 to 4, with a right-click list, a copy menu, Minimize and an option to hide the inputs. They show the client's stored chat lines and send through the client's own chat.
- On-screen pieces: the vitals in four forms, the target bar in the retail toolbar's layout, the combat bar and jump meter, health bars above monsters the character attacked (option, on by default), the plugin bar in the new look (it lists the client's plugins and calls the client's plugin actions), and the key command Hide UI for screenshots.
- Map, Atlas and Compass: the Map page shows the world map with Waypoint's marks, routes and destinations, zoomed with the wheel and panned by dragging; the Atlas page lists the bundled places (a copy of the GoArrow place list, with its license) and places the player imports. The Compass replaces the retail radar: a round map in a gold ring that follows the character, with the live objects, the coordinates, an arrow and the distance to the destination. Impassable terrain in red and contour lines are options for the Compass and the Map.
- Wiki window: an optional window that shows a self-hosted wiki in the engine's browser (option on the Game Play page, on by default; only private network addresses are taken).
- Autopack: rules that put items into chosen packs (up to 256 rules of up to 8 conditions each), with a window to edit them and an import of `.utl` rule files.
- Item database and Global Inventory: every character's items are saved with their appraised details and kept current; the Global Inventory window searches and filters them across characters. A Virindi item database can be imported.
- Housing windows: the House window for the covenant crystal (Buy and Maintenance) in the vendor window's look; every press is the client's own housing step.
- Server windows in the new look: vendor, trade, loot, salvage, confirmations and questions, the barber and chess.
- Interface Scale: any whole percent from 80 to 120. With no saved value, the first start picks 80, 100 or 120 % from the monitor's height. The art is made at 80, 100 and 120 % and resampled between them. Game Play, Character, Config and Keybinds keep their place after a settings change.
- Keybinds page: the new key set (version 8) with its own key files; retail key files are loaded in the retail keyboard window with the interface off.

### Auto Buff and Summon

Added 2026-12-13. Two macro functions of the Shortcut Menu; `Auto Buff` takes the place of `Buff Sequence`.

- `Auto Buff` buffs by itself: the masteries of trained and specialized skills, attributes, regenerations, Armor and protections, Impenetrability and banes, and the auras for the held item. Each is cast at the highest known level the buffed skill can cast with 30 points to spare, the magic skills first. `Additional Spells and Items` holds added spells and items. A press casts the whole series; `Autocast` casts only what is due. Stamina and mana recovery act during a run.
- `Summon` holds a list of essences with a default, `Autofill Spirit` and `Autofill Spirit Below`. When the default is gone or used up, the next one takes over.
- Saved `Buff Sequence` slots, and essence slots with `Autocast` or `Autofill Spirit`, load as the new functions.

In the same change, the item list's box holds its three rows whole at every interface scale.

### Range shading

Added 2026-12-13. With a monster selected in a combat mode, an attack slot of the Shortcut Menu (spell, wand spell, melee, missile) that cannot reach it in that mode turns the red of a pressed macro's slot. The option `Shortcut Range Indicator` on the Game Play page turns it off (on by default). The rules are the server's, in `PersonalUIRange.*`:

- Spells and wand spells: the distance without height, center to center, against the spell's base range plus the trained skill times the spell's range per point, capped at 75 m. A wand spell uses the wand's spellcraft, or the buffed skill without one. Fellowship spells are never shaded.
- Missiles: the distance with height against the launcher's range, and the server's arrow arc from the shooter's height to the slot's attack height on the target. With fast missiles on, a slot may turn red early, never late.
- Melee: only with `Use Charge Attack` on, past 15 m between the two bodies.

The held wand or launcher is appraised once, quietly, when its details are not known yet. The console line `personal.UI.Shortcuts range` prints each slot's judgment. In the same change, the Development Dashboard is hidden only at the start of a test run, so it stays open after a click. Tests: `PersonalUIRangeTests.cpp`, `PersonalUIShortcutBarsTests.cpp`, `PersonalDevServiceTests.cpp`.

### Scrolling Combat Text

Added 2026-12-14.

- `Scrolling Combat Text` (Settings, Game Play, on by default): damage numbers, `EVADE` and `RESIST` rise above a monster and fade; damage taken shows above the character in red; a critical hit is larger, orange to red. The numbers are gold with an even shade from top to foot, drawn in code, at one size whatever the `Interface Scale`.
- The health bars above monsters and the selection brackets are also drawn at one size whatever the `Interface Scale`.
- Placement: on a server that sends the health change of each monster with its id (the client asks for it only while the option is on), every monster hit gets its own number, ring spells and damage over time included. On other servers only the selected monster gets numbers: melee and missile hits, and spells when it is the only monster of its name nearby or the spell has one target. Damage over time shows where the server sends its lines.
- A monster killed by its first hit shows its number where it stood.
- `Auto Buff` with `Autocast`: a run takes every spell that is due or will be within 5 more minutes, so a series is cast in one run with one change of combat mode each way.
- During an `Auto Buff` run the recovery functions are measured against the `Non-Combat Threshold` and act before each buff.

Tests: `PersonalCombatTextTests.cpp`, `PersonalHealthBarsTests.cpp`, `PersonalUIShortcutBarsTests.cpp`.

### Chat filters

Added 2026-12-15.

- 32 line filters in 7 groups under the channel table on Settings, Chat, each with the table's five check boxes. A ticked box shows the line in that window; all are ticked at first. They are saved per computer, and `Defaults` resets them.
- Lines are matched as the Chat Filters plugin does. One line of the client's chat handling (`ACEUIGameplayBinder.cpp`) is changed and marked.

Tests: `PersonalUIChatFiltersTests.cpp`, `PersonalUISettingsTests.cpp`, `PersonalUISettingsPicturesTests.cpp`.

### Nearby

Added 2026-12-15.

- `Nearby` is the first tab of `Find Target`, open when the window opens: every named object within `Detection Range`, grouped by name with a count. Groups open and close, and each row shows the object's icon. Fellowship members are listed under `Fellow: <name>`.
- Four orders (`Default`, `Distance`, `Name`, `Relevance`); `Players`, `Monsters`, `Other`; `Expand All`; `Filter by Name`.
- A click selects the object and sets the destination arrow.
- The list is built about once a second, only while the tab is in front.

Tests: `PersonalUINearbyTests.cpp`, `PersonalUIFindTargetTests.cpp`.

### Hover Descriptions

Added 2026-12-15.

- `Hover Descriptions` (Settings, Game Play, on by default) replaces the small tooltip on items and spells of AC++ with one card: what the item is for, protections, ratings, properties, tags, spells with the mana bar, needs (green when met, red when not), enchantments, value and burden.
- The card is 351 px wide at 100 %, with the thin brown border and rows at the size of regular text. A value raised by an enchantment is green. Ratings sit in cells a quarter of the row wide (`Dmg`, `Dmg Res`, `Crit Dmg`, `CDR`). Ratings and properties a server puts only in an item's text are shown in their sections.
- Holding Shift keeps the card: a spell row opens that spell's card beside it, and the `Enchantments` line opens the list with each enchantment's effect. Near the right edge of the screen it opens at the left.
- The item database keeps nether protection, which values an enchantment raised and which spells are enchantments.
- An item not yet known shows a short card and is appraised once, quietly.
- Macro and function slots keep their tooltips.

Tests: `PersonalUIHoverCardTests.cpp`, `PersonalUIItemDbTests.cpp`.

### Final fixes

Added 2026-12-15, from the final testing of the interface.

- The Autopack window is as tall as the main menu window.
- The Global Inventory window is at most 1,720 px wide. Its rows show the hover card, and a click on a row also selects the item's slot.
- A second click on the Compass's `Enter Coordinates` clears the destination.
- `Clear Page` sits in the Shortcut Menu's head and asks before it clears the page.
- The side packs no longer have windows of their own: the main pack's window shows a side pack in its place, sized by its top edge, with a scrollbar in the last column when the items do not fit.
- `Vitality` is a rating cell on the hover card.
- The chat filter `All Casts` no longer decides lines that `You Cast` or `Others Cast` match.

Tests: `PersonalUIAutopackTests.cpp`, `PersonalUIBackpackTests.cpp`, `PersonalUIChatFiltersTests.cpp`, `PersonalUICompassTests.cpp`, `PersonalUIGlobalInventoryWindowTests.cpp`, `PersonalUIHoverCardTests.cpp`, `PersonalUIShortcutBarsTests.cpp`, `PersonalUITextSizeTests.cpp`.

### Last fixes

Added 2026-12-15, from the last testing of the interface.

- The name at the top left of the main pack's window is the shown pack's name: the main pack's, or the side pack's while a side pack shows. It follows a rename at once, and `Rename Pack` on it renames the shown pack.
- The Backpack page's `Ratings` row `Critical Damage Reduction` is named `Critical Damage Resist`.
- Settings, Game Play is split at the center: the five buttons centered in the left half, and on the right a box with the groups `User Interface Options` and `Shortcut Menu Options`, moved there from Config with all their rows and saved values. Game Play has no `Defaults`, and Config's `Defaults` no longer resets the moved options.
- Config shows the client's two newer options: `Use AC1 Daytime Sky Colors` with the sky options, and `Lumen Indirect Lighting (Experimental)` with the graphics options where the client supports it. Config's `Defaults` sets them to the client's defaults.
- The world hover name is hidden while the client's hidden-world view (Alt+H) is on.
- A slot key made of a held letter and a key (V held, then 1) is kept across a restart.
- The default layout and key set (2026-12-16) are the fork owner's: the windows' places, sizes, pinned and snapped states, kept as distances to the nearest screen edges or the center so the layout keeps its shape on other screens and scale steps (on a narrower screen the vitals, status bar and Shortcut Menu stay between the chat and the Auxiliary Menu), his key set, and his interface options. Saved settings are kept; the defaults apply where nothing is saved and to `Defaults`.
- A default layout for each usual screen size (2026-12-16), each arranged by the fork owner on a screen of that size: 1920x1080 at `Interface Scale` 80 %, 2560x1440 at 90 %, 3440x1440 at 100 % and 3840x2160 at 120 %, each with its own window places and sizes, Shortcut Menu scale and Compass size. A profile gets the layout of its screen's size at the first start (the exact size, else 2.1 times as wide as high or more the 3440x1440 one, else by height: up to 1200 the 1920x1080 one, up to 1600 the 2560x1440 one, above that the 3840x2160 one) and keeps it when the screen changes; a window reset chooses again. Saved places are never replaced. `AC++` is on for a new player; a player who turned it off keeps it off.
- The chat font is part of each layout (2026-12-16): Arial at every size, and `Chat Font Size` Medium at 1920x1080, Large at 2560x1440 and 3440x1440, Extra Large at 3840x2160. A profile with nothing saved for them gets them, also when a window reset chooses another layout; a saved font or size is kept. The Chat page's `Defaults` gives Arial and the size of the layout in use.
- Pop-ups (drop-down lists, right-click menus, the chat button's list of chat windows, tooltips and the hover card) take clicks wherever the game window is: in a borderless window on a larger monitor and on a monitor left of the main one, a click on a list or menu row closed it without acting, because a press (desktop space) was compared with places kept while painting (the window's space).
- The interface is named `AC++` (2026-12-17): the plugin entry in the Plugin Manager with a new description, the Action Deck switch's tooltip and the Keybinds page's key file texts. Saved settings, key sets and key files keep their stored names and load as before.
- `Sort Pack` in an item's right-click menu (2026-12-17), after `Move to Pack`, on the Backpack page and in the main pack's window: its list, `Item Type`, `Weight` and `Value`, sorts the pack that holds the right-clicked item at once, also with several items selected. It is drawn not available while that pack is protected. The `Sort` gem, its menu of sort types and its tooltip left the pack headings, whose line now runs to the end; the sort type is no longer saved.
- Brighter row hover looks (2026-12-18): the pieces `row_hover`, `drop_row_hover` and `drop_green_row_hover` are new at every size set, taken from the interface's public art, [ACUI](https://github.com/gvbz/ACUI). The tables of the Quests and Community pages draw their rows without a piece and follow them: a hovered row is `#261E13` (the mean color of `drop_row_hover`, was `#141416`), a selected one `#41321A` (the mean of `drop_row_selected`, was `#1F1F22`). The Map's and the Atlas's lists and the selected command on Keybinds kept their grey until 2026-12-24.

Tests: `PersonalUIBackpackTests.cpp`, `PersonalUIDefaultLayoutTests.cpp`, `PersonalUIDesktopSpaceTests.cpp`, `PersonalUIHudTests.cpp`, `PersonalUIScaleTests.cpp`, `PersonalUISettingsTests.cpp`, `PersonalUISettingsPicturesTests.cpp`.

### Interface fixes

Added 2026-12-24. A retail keymap that marks Left Control as a key that does nothing took the key from `Quick-show pinned windows (hold)`: the default layout's pinned windows could not be shown, and a pinned main menu window hid the tabs that lead to Keybinds.

- No `Pin` on main menu windows; `Close` stays at the right end of the section row, and Escape always closes them. A window saved as pinned opens whole, and the saved pin is dropped when `UIWindows.json` is read (`PersonalUIWindowLayer`). Removed: `SetPinned`, `IsPinned` and the console command in `PersonalUIMenu`, the button and `AreRowsShown` in `PersonalUIMenuWindow`, `bPinnedLine`, `PaintPinned` and `PinnedLinePx` in `PersonalUIWidgets`, `PinnedRect` and the hit test for the hidden rows in `PersonalUIWindowFrame`. The Shortcut Menu and the plugin bar pin as before.
- Quick-show always has a key (`PersonalNewInterfaceKeys::KeepQuickShowKey`). With none in Key 1 to Key 3 it gets Left Control in Key 1, taken from the do-nothing list and from another command of its context. Then every do-nothing entry for one of its keys alone goes, in any group: `ACEInputBindings::Matches` lets such an entry of a group that is active with the command's (`QuickslotCommands`) win over it. Entries with a modifier (Ctrl+1) stay. It runs from the interface's own key poll while no keys are edited (the start, the switch to AC++, a keymap import; no edit in Thwargle's importer) and with every change on the Keybinds page. The retail key set is not touched.
- Settings, Game Play has a sixth button, `Keybinds`, after `Help`.
- Buttons that are not available are grey: `button_red_disabled`, `button_grey_disabled` and `targetbar_split_disabled` are new at every size set, and so are `button_red_low_disabled` and `button_grey_low_disabled` for the low-profile buttons, which showed their pressed picture before (seen on `Add` on Friends; the others are always available). `button_menu`, the buttons of Game Play, has none: they are always available too. A button that waits for an entry (`Create Fellowship`, `Squelch Character`, `Salvage` and others) has the not-available label color too; before, only its picture changed. One rule in `SPersonalUIButton::OnPaint`.
- Fellowship: the vitals bars are drawn over a selected or hovered row's ground. Map and Atlas lists have the row colors of the other tables, and the selected command on Keybinds is `#41321A`. `Trade` on the green arrow is dark (`#0B1A0D`). In the 2560x1440 layout Chat 3 and 4 are 621 wide and meet their neighbors.
- The installer's copy box says that copied keybinds replace the default set of AC++.

Tests: `PersonalQuickShowKeyTests.cpp`, `PersonalUIButtonStatesTests.cpp`, `PersonalUIMenuWindowTests.cpp`, `PersonalUIThemeTests.cpp`, `PersonalUIDefaultLayoutTests.cpp`, `PersonalUISettingsTests.cpp`.

### Files

- Own code: `Private/Personal/UI/` (370 files), tests `Private/Tests/Personal/PersonalUI*Tests.cpp` (71 files), art, fonts and layout data `Data/Personal/UI`, the atlas places `Data/Personal/Atlas`.
- T edits, marked `// personal: new-interface`: 45 lines in 18 of Thwargle's files. Most are one include and one call into own code: the plugin entry in `UACEPluginSubsystem::Discover`, the key actions in `ACEInputBindings.cpp`, the replaced windows and panel keys in `ACEUIGameplayBinder*.cpp` (15 lines in `ACEUIGameplayBinder.cpp`), mouse look, wheel zoom, the hover name and the 3D view in `ACEPlayerController.cpp` (6), the plugin bar's visibility in `ACEPluginDesktop.cpp`, the two options in `ACERuntimeOptions.h`, and the engine's web browser module in `ACEClient.Build.cs` (for the wiki window).

### Tests

`ACE.Personal` (696 tests with `-nullrhi`), and `ACE.Personal.UI` (572 tests with `-RenderOffscreen`) at 80, 90, 100, 110 and 120 %. The picture tests compare the windows with reference pictures that are not in the repository; without them they skip. Thwargle's groups as before: `ACE.Plugins` 114 of 119 (the five failures are his known ones), the weather and sky tests with his known `ACE.RetailParity.Weather` failure, and the launcher and login tests.

### Checked

In game on a local ACE server, in the editor's game mode after each part, and in a packaged client of the merged tree (2026-12-12).

### Baseline

Not measured as a separate row. The Map and the Compass build their terrain layers on a worker thread.

### Depends on (Thwargle's code)

The plugin registry (`UACEPluginSubsystem`), the retail UI binder (`UACEUIGameplayBinder`) and its window names, the session's objects and selection (`FACESession`), the client's chat lines and channels, Waypoint's places, routes and map functions (`ACEWaypoint`), the Action Deck's macro syntax, the item use and use-with calls, and the retail housing, vendor, trade and salvage steps.

## 13. Layout dump

| | |
|---|---|
| Merged | 2026-12-17, client v184, in the commit that added this section |
| Setting | None: test code only, nothing in the client changes |
| Needs | An offscreen run of the editor (`-RenderOffscreen`); the DAT files for the chat, Compass, chess and barber scenes |

### What it does

A group of automation tests, `PersonalDump.UILayouts`, that writes every AC++ window as data: for each window and state, at Interface Scale 80, 100 and 120 with the default layout, key set and options on, a JSON file with every element the client draws for it (pieces, text, fills, lines, game art, shapes), in drawing order, and a PNG of the window alone on a clear ground. It also writes the four default layouts (each window's place, anchor, snapping and the options each layout sets). The data is published in the ACUI repository, `layouts/`.

The group is not part of the groups run before a merge (`ACE.Personal`, `ACE.Personal.UI`): its names do not start with `ACE`.

### How it works

- The elements come from Slate's own draw list while the window paints, read through Slate's debugging events (`FSlateDebugging::BeginWidgetPaint`, `EndWidgetPaint`, `ElementTypeAdded`): every element a widget inside the window adds is kept with the widget that added it, and read after the window's paint ends, sorted by layer and then by the order added. Pop-ups that paint after the window (a drop-down's list) are read as extra roots.
- A piece is found by its texture: every piece's brush at every set (80 to 160), the tab parts (`PersonalUIFadePieces`), the drop-down faces made for a height (`DrawnWhole`) and the slot lines (`SlotLineBrush`) are mapped to their names before the paint.
- Text is read back from the shaped glyphs through a table of each font's glyph indices (made by shaping the characters the scene shows); the font and size come from the text block that drew it. The chat's game font (drawn glyph by glyph from the DAT font) is written as one text element per line widget. A text is a fixed label when it, or its text block's whole text, is a string literal of the client's source.
- Since 2026-12-24 a text wider than its box carries its clip, its font size is apart from its line height, a wrapped text is one record per line, and a text on a control that is not available has the color it is drawn with (45% cover).
- The PNG is made from two renders of the scene, over black and over white: each pixel's cover and color follow from the two.
- Game art in the scenes is a small one-color texture per kind (item icon, spell icon), written as `game_art`.

### Files

| File | Role |
|---|---|
| `Private/Tests/Personal/PersonalUILayoutCapture.h` | The capture: the draw list to JSON elements |
| `Private/Tests/Personal/PersonalUILayoutDump.h/.cpp` | Rendering, the clear-ground PNG, the files, the shared fixture (gvbz's defaults on) |
| `Private/Tests/Personal/PersonalUILayoutDump*Tests.cpp` | The scenes: Standing, Menu, Shortcut, World (chat, Compass), Server, Tools, Dat (barber, wiki), Defaults |
| `Private/Tests/Personal/PersonalUILayoutDumpFilled*Tests.cpp` | The filled scenes: FilledMenu (Community, Spells, Character, Quests, World), FilledTools (Global Inventory, Find Target, Autopack), FilledChat |

Output: `-PersonalLayoutDump=<folder>`, else `Saved/Automation/LayoutDump`; `-PersonalLayoutDumpScales=<list>` for other scales.

### Filled windows

Added in the commit "Tests: the layout dump with filled windows". Every window whose list, table, grid or text area was empty in a scene now has a second state with made-up data (`<state>_filled`, or a plain name such as `harmful`, `numbers`, `no_rules`, `house_paid`); the empty states stay as they were. Each filled state shows every kind of row the window draws: a plain row, a row selected and another hovered, a row not available where the window has one, a long text cut, enough rows for the scrollbar, every column, the group headings, and each mark or color (online and offline, specialized and trained, a spell about to run out, a timer, a row not carried).

- The data goes in through the windows' own test hooks (`SetSnapshotForTests`, `SetSourceForTests`, `SetEnvForTests`, `SetObjectsForTests`, `SetWorldForTests` and the like), or through the client's own model where it decides the rows (the Spellbook and Components through `PersonalUISpellsModel::Read`, the Character pages through `PersonalUICharacterModel::Read`). Made-up names only; item and spell icons stay one-color stand-ins, now also in the loot, vendor, salvage, trade and macro windows (a pack's state with stand-in art).
- Hover: `PersonalUILayoutDump::Hover` sends a row the mouse's enter and move, as Slate does, after a first paint (the new `Before` step of `DumpDesk`); the Global Inventory's tables get a mouse move at a cell's middle.
- Scrolling Combat Text: a scene of its own, `combat_text/numbers`, with every kind of number the feature has (a hit, a critical hit, `EVADE`, `RESIST`, damage taken) placed by the feature's own layout 0.7 s into a fight, over two creatures (one with its health bar) and the character, which stand in as plain boxes (`game_art` `creature` and `character`).
- Chat: the main window with a line of every channel color the filters name (errors shown too) and chat windows 1 to 4 with their own channels, in a chat world of its own so the other chat scenes keep their lines.
- The capture: text a widget paints at a point (a box of a pixel or two: the Global Inventory's cells, the map's labels) is now written with its line's own box, its width and the font's line height from that point. This corrected the Compass and the empty Global Inventory states as well.

### Open

- A turned piece drawn in part (the vertical vitals) is written with `source` (its part of the picture) in place of `clip`.
- Some rows have no hover look or no selection in the client, so their filled states show none: the Character pages' stat rows (no hover look), the Information, House and Components rows (not interactive), the salvage and trade slots (their selection is the game's selected object), the macro window's icon grid (no hover). The fellowship holds at most nine, which fit without a scrollbar.
- Data the client holds as its own strings (skill names, spell components, statuses) is written as a fixed label (`sample` false), as the source's literals decide.

## 14. Release channel

| | |
|---|---|
| Merged | 2026-12-17, client v185, in the commit that added this section |
| Setting | `[Personal.Release] Channel` in `GameUserSettings.ini`, `test` or `stable`; no control for it yet |
| Needs | For a release: Inno Setup 6, and the GitHub CLI for the publish step |

### What it does

The client has a build number of its own, AC++ 1, 2, 3, beside the version of Thwargle's client it is built on, and looks for newer builds in this fork's releases in place of thwargle.com. It installs as AC++, in its own folder with its own shortcuts and uninstall entry, so AC:Unreal stays as it is. The login screen shows `Version <version>, AC++ <build>`, its Updates page offers and installs a newer build, and `Release notes` opens the fork's release. The window title is `AC++`.

### How it works

- Thwargle's update code stays: his manifest format (schema 1), parser, size and SHA-256 checks, download and update helper. Where it names his host, his installer or his release number, it asks `PersonalRelease` instead.
- The build number is `PersonalRelease::Build`, raised by one for every published build and never used twice.
- Channels: `test.json` and `stable.json` on the branch `acpp-channel`, which holds no source, read from `raw.githubusercontent.com` without a redirect. The channel is a saved setting. Where nothing is saved, the first start saves the build's default, so an install keeps the channel it started on. Any value but `test` counts as `stable`.
- The version text in a manifest is digits and dots, his version with the build number added (`2026.12.16.185.1`): his parser takes nothing else.
- Downloads come from `github.com/gvbz/ACE/releases/download/acpp-v<build>/ACpp-Setup-v<build>.exe`. The final address may be that one or GitHub's store for release files (`https://release-assets.githubusercontent.com/`), the rule his plugin downloads have.
- The installer (Inno Setup) is per user, in `%LOCALAPPDATA%\Programs\ACpp`. On a first install it offers to copy servers, accounts, settings, journal and plugins from AC:Unreal; it only reads there, and a file already in the AC++ folder stays. An update runs the same installer silently through his update helper, into the folder the client was started from.
- `Personal-Release.ps1` makes the installer from a finished package: it refuses a changed tree, another branch or a build number already tagged, copies the package without saved data, logs, symbols and DAT files, stops if any is left, and writes the installer, the channel file and a record of the commit, its tree, the size and the SHA-256.
- `Personal-Release.ps1 -Publish` checks that the tag and its commit are on GitHub and that the installer is the one recorded, then makes a draft pre-release. It pushes nothing. The draft is published by hand, and the channel file is pushed last, so no client is offered a file that is not there.
- A release is packaged with the engine at its usual `Program Files` place: the engine's folder is compiled into the program.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalRelease.h/.cpp` | Build number, channel, addresses, allowed download address, window title |
| `Unreal/Build/VR/Personal-Installer.iss` | The installer |
| `Unreal/Build/VR/Personal-Release.ps1` | Payload, installer, channel file; the draft release |
| T `Private/ACEUpdateSubsystem.cpp` (21 marked lines) | Addresses, installer name, build number, two messages; 8 of the lines are in his tests |
| T `Private/ACELoginLobby.cpp` (4) | The version line, the Updates page, `Release notes` |
| T `Private/ACEClientBuild.cpp` (2) | The window title |
| T `Unreal/Build/VR/Update-Client.cpp` (1) | The message of a failed update |

### Tests

`ACE.Personal.Release`: `Addresses` (names, addresses, which final addresses are allowed, the title), `Channel` (default, saved, bad values), `Offer` (his installer or another build's is refused; only a newer build is offered). Thwargle's `ACE.Updates` tests run with the fork's names.

### Open

- The channel has no control on the login screen yet, and `stable` is not open.
- The installer is not signed, so Windows warns before it runs.
- The Linux and Android messages still name thwargle.com; the fork does not build those.

### Depends on (Thwargle's code)

`ACEUpdates::ParseManifest` and `UACEUpdateSubsystem` (manifest schema 1), `Update-Client.cpp` (installs into the folder it was started from), `Windows-Prerequisites.iss`, `Get-WindowsPrerequisiteVersions.ps1`.

## 15. World pack, Terrain Shadows and Fixed Shadows

| | |
|---|---|
| Merged | 2026-12-18, client v185, in the commit that added this section |
| Settings | `Terrain Shadows` (`PersonalTerrainShadows`) and `Fixed Shadows` (`PersonalFixedShadows`), check boxes after `Far Terrain Horizon`, on AC++ Settings' Config page and in the options window. Both on by default; Defaults includes them. Since section 18, `Fixed Shadows` is no longer an option: it always applies at Shadows High and Cinematic |
| Needs | `Terrain Shadows`: Shadows at Low or higher. `Fixed Shadows`: Shadows at High or Cinematic. Both are off with Classic rendering. Neither needs `Far Terrain` |

### What it does

- **Terrain Shadows:** hills shade the land, the far terrain, buildings and trees behind them, at any distance, at sunrise, at sunset and by moonlight. No shadow map is used for it: terrain stays out of the shadow maps, as in Thwargle's client.
- **Fixed Shadows:** what casts a shadow is measured from the player, not the camera. Trees and rocks cast whenever they are loaded (before: within 200 m of the camera), and the sun's shadow maps have one range, 1,050 m at cascade exponent 3. Shadows no longer come and go when the camera zooms out or turns.
- **World pack:** one file that describes the whole world, made from the DAT files on the first start and read from disk after that.

### The content key

`PersonalDatKey` makes a number from what a DAT file holds: its iteration, file count and file table (id, size, date and iteration of each file, sorted by id). The path and the time of the DAT file on disk do not count, so the same content gives the same key on every PC. It is read from the files the client has already opened and takes about 25 ms, once, at world entry.

- The world pack and the far terrain's files are named with it: `FarTerrain_<key>_<artwork>.bin` and `FarTerrainTiles_<key>_<artwork>.bin` (in place of the names and key in sections 2 and 3). Older files of the same kind are removed after a newer one is saved.
- The tiles file is limited to 128 MB: a save past that first drops the tiles not used for the longest time, down to 96 MB.
- `GetSourceFingerprint` in Thwargle's `ACEDatDatabase.cpp` returns it, so the client's own disk caches are not rebuilt when only a DAT file's date changes. All of them rebuild once after the update to this version.
- His terrain texture cache (`PCodes`) holds 4 GB in place of 512 MB, and the limits of all caches are also applied at the login screen. Before, a login deleted up to 1.4 GB of terrain textures and the client made them again.

### The world pack

`Saved/Personal/WorldPack_<key>.bin`, 54.4 MB. `UPersonalWorldPackSubsystem` starts it at world entry, on a worker thread, on desktop only. It stays compressed in memory, and a reader unpacks one part at a time. Each layer has its own version, so a change of one does not rebuild the others.

| Layer | Content |
|---|---|
| Heights | Lowest and highest corner of each landblock, and the DAT's 256 heights |
| Horizon | How high the land stands against the sky, at every 24 m corner (2,041 x 2,041), in 16 directions, out to 11.5 km. One byte, linear in the tangent |
| Horizon distance | The distance that corrects the horizon for a point above the ground, fitted for 30 m. One byte, 255 x sqrt(24 m / distance). 28.6 MB compressed |
| Sky | Share of the sky the surrounding land leaves open (section 16) |
| Ground | Height of every corner. 1.2 MB compressed |
| Buildings, Lights | 6,979 buildings and 41,980 lights, with their places |

Lights is read by Far Lights (section 17), Buildings by far scenery (section 19).

### Terrain Shadows

- A light function on the sun (by night the moon, which is the same light) with one material, `M_PersonalTerrainShadow`. It reads the horizon by world position and takes the light away where the horizon toward the light is higher than the light. It covers all that the sun lights, near and far.
- Only the two stored directions beside the light's bearing are on the graphics card, blended by bearing: 8 MB of angles and 8 MB of distances. They are read on a worker and replaced when the light passes a stored direction. Two more textures hold the ground height (4 MB) and the 256 heights.
- Tall objects: a point H meters above the ground gets the horizon's tangent minus H / distance, so a tower top can be in the sun while its foot is in shadow. The ground between corners is the cell's two triangles, as loaded terrain is drawn.
- The direction is taken before the client's 0.12 degree step, so the shadow's edge moves smoothly.
- Without a pack (the first seconds of the first start) there is no terrain shadow.
- The material is a file made by the commandlet `-run=PersonalTerrainShadowMaterial` from the shader code in `PersonalTerrainShadowMaterial.cpp`. A test fails when the file and the code differ.

Console variables: `personal.TerrainShadow.Draw` (the option), `.EdgeSoftness` (0.03), `.Strength` (1), `.TallObjects` (1).

### Fixed Shadows

- `PersonalShadows::ReferencePoint` gives the player's place where the client used the camera's to choose the shadow casters.
- `FloraShadowDistCm` lifts the 200 m limit of trees and rocks.
- `UPersonalShadowsSubsystem` writes the range and the cascade exponent to the sun when they differ, and puts the client's values back when the option is off or Shadows is below High.

Console variables: `personal.Shadows.Fixed` (the option), `.Range` (300 to 3,000 m, 1,050), `.Exponent` (1 to 5, 3), `.TreesAlways` (1).

All eight controls are on the Development Dashboard's `Shadows` tab.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalDatKey.*` | The content key, file names, removal of older files |
| `Private/Personal/PersonalWorldPack.*`, `PersonalWorldPackSubsystem.*` | The pack: layers, file, start |
| `Private/Personal/PersonalHorizon.*`, `PersonalWorldIndex.*` | The horizon layers; the building and light indexes |
| `Private/Personal/PersonalTerrainShadow.*`, `PersonalTerrainShadowMaterial.*` | The shadow on the sun; the material's code and commandlet |
| `Private/Personal/PersonalShadows.*`, `PersonalShadowsSubsystem.*` | Fixed Shadows |
| `Private/Personal/PersonalOptionVariable.*` | One setting as an option and a console variable |
| `Unreal/Content/Personal/M_PersonalTerrainShadow.uasset` | The material |
| T `Private/Dat/ACEDatDatabase.cpp` (2 marked lines), `Public/Dat/ACEDatDatabase.h` (1) | The fingerprint takes the content key; its comment |
| T `Public/Dat/ACEDiskTileCache.h` (1) | The 4 GB limit |
| T `Private/ACEDatSubsystem.cpp` (2) | The cache limits at the login screen |
| T `Private/ACESkyDomeActor.cpp` (1) | The call at the sun |
| T `Private/ACETerrainPresenterComponent.cpp` (2), `Private/ACELandblockActor.cpp` (2) | Casters from the player; the distance of trees and rocks |
| T `Public/ACERuntimeOptions.h` (2), `Private/UI/ACEVideoSettingsWidget.cpp` (2) | The two options and their check boxes |
| T `Unreal/Config/DefaultGame.ini` (1, for the line below it) | `/Game/Personal` is cooked |

### Measured

- World pack: 13.7 s for the first start's build, in the background; 0.014 to 0.019 s to load it later. One direction unpacks in 2.3 ms.
- Frame rate (RTX 5080, 3440x1440, editor build in game mode): 229 FPS with the terrain shadow on and off; 236 FPS with and without the correction for tall objects. Not measured in a packaged client.
- Terrain shadow against an exact march over the land, 20,000 corners and 16 bearings, wrong in percent:

| Height above the ground | Sun 2 degrees | Sun 10 | Sun 25 | Sun 45 |
|---|---|---|---|---|
| 0 m | 5.1 | 3.5 | 1.2 | 0.4 |
| 10 m | 13.2 | 6.5 | 1.3 | 0.2 |
| 30 m | 8.2 | 2.7 | 0.6 | 0.3 |
| 60 m | 17.0 | 3.3 | 0.7 | 0.2 |
| Without the correction: 10 / 30 / 60 m | 15.3 / 26.5 / 38.4 | 11.5 / 19.5 / 26.3 | 3.7 / 6.9 / 9.3 | 0.9 / 1.8 / 2.4 |

### Tests

- `ACE.Personal.WorldPack`: `Key`, `OldFiles`, `File`, `Horizon` (against the exact march).
- `ACE.Personal.TerrainShadows`: `Math`, `Options`, `Material` (file and code are the same), `Drawn` (a rendered plane matches the math).
- `ACE.Personal.Shadows`: `Settings`, `Rules`.

### Limits

- The shadow's edge is as coarse as the 24 m grid. Far peaks are a little low in the smoothed heights, so some far shadows are missed.
- About 10 m above the ground, at a very low sun, most errors are shadow where there should be light.
- Buildings and trees cast only through the shadow maps, within the range above.
- A DAT file changed in place with the same sizes, dates and iterations keeps its key.

### Depends on (Thwargle's code)

`AACESkyDomeActor::UpdateWorldLighting` (the sun's final direction), `RefreshOutdoorShadowCasters` and `RefreshEntityShadowCasters`, `ApplySceneryShadowWinners`, `FACEDatDatabase::GetSourceFingerprint`, `ACEDiskTileCache::MaintainAfterDatLoad`. In this fork: the far terrain's world bake (section 2), which gives the heights.

## 16. Sky Visibility

| | |
|---|---|
| Merged | 2026-12-18, client v185, in the commit that added this section |
| Setting | `Sky Visibility` (`PersonalSkyVisibility`), a check box after `Fixed Shadows`, on AC++ Settings' Config page and in the options window. On by default; Defaults includes it |
| Needs | The world pack (section 15). Off in dungeons and with Classic rendering. Does not need `Far Terrain` or `Terrain Shadows` |

### What it does

Valleys, gullies and the feet of cliffs get less light than open ground, by how much of the sky the land around them hides. A slope in the open is not darkened for being a slope. It shows most at dusk, at night and in rain, when little direct light gives the ground its shape.

### The sky layer

- The world pack's `Sky` layer holds, for every 24 m corner, the share of the sky that the surrounding land leaves open, in one byte. It is made from the 16 horizon angles. The slope of the corner's own plane (through its neighbors) is taken off each angle first, only where the ground rises in that direction.
- This is version 2 of the layer; version 1 counted the corner's own slope. An existing pack gets only this layer again on the next start.

### The pass

- One post-process material, `M_PersonalSkyVisibility`, on the player's camera (`AddOrUpdateBlendable`), so the paper doll and other scene captures are not touched. It runs at `BL_SceneColorBeforeDOF`, before the tonemapper.
- Each pixel's world position gives the place on the land. The picture there is multiplied by 1 - K x (1 - visibility)^Contrast. K is `Strength` inside a terrain shadow and `StrengthInSun` outside one, blended at the shadow's edge. The shadow comes from the same textures and shader code as Terrain Shadows; with Terrain Shadows off, every place counts as in the sun.
- The effect is full at the ground and gone 30 m above it, so towers and treetops see more sky than the ground below them.
- It fades out with the client's fog, from the same fog values as the client's own materials. The sky is left alone.
- It is on outdoors and inside buildings, as the far terrain is, and off in dungeons, in portal space and at the login screen.
- The ground height and the 256 heights are on the graphics card once, for this pass and Terrain Shadows (`UPersonalTerrainGroundSubsystem`).
- The material is a file made by the commandlet `-run=PersonalSkyVisibilityMaterial`. A test fails when the file and the code differ.

Console variables: `personal.SkyVisibility.Draw` (the option), `.Strength` (0.85), `.StrengthInSun` (1), `.Contrast` (1; 0.5 to 4). All four are on the Development Dashboard's `Lighting` tab.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalSkyVisibility.*` | The option, the math, the pass on the camera |
| `Private/Personal/PersonalSkyVisibilityMaterial.*` | The material's code and commandlet |
| `Private/Personal/PersonalTerrainGround.*` | The ground textures shared with Terrain Shadows |
| `Private/Personal/PersonalTerrainShader.*` | The shader code and the making of a material, shared with Terrain Shadows |
| `Private/Personal/PersonalHorizon.*` | The sky layer (`BuildSky`, `HiddenSky`) |
| `Unreal/Content/Personal/M_PersonalSkyVisibility.uasset` | The material |
| T `Public/ACERuntimeOptions.h` (1 marked line) | The option |
| T `Private/UI/ACEVideoSettingsWidget.cpp` (1) | Its check box in the options window |
| T `Private/Tests/ACERetailMeshTests.cpp` (2) | The test `MeshApplication` removes the disk tiles it makes |

### Measured

- The new layer in an existing pack: 0.14 s, 0.20 s with loading and saving the file. 2.03 MB compressed.
- Land that sees less than 90% of the sky: 37.4% (66.9% when the own slope counted). Less than 70%: 4.6% (15.1%).
- Graphics memory: 4 MB with Terrain Shadows on, 8 MB with it off.
- Frame rate (RTX 5080, 3440x1440, first version, editor build in game mode): 219 to 234 FPS across screenshots with it on and off, no clear difference. Not measured in a packaged client.

### Tests

`ACE.Personal.SkyVisibility`: `Layer`, `World` (the layer on the real land), `Math`, `Drawn` (a rendered pit matches the math), `Options`, `Material` (file and code are the same), `Pass` (on the camera outdoors and in buildings, off in dungeons). `Drawn` and most of `Pass` need a renderer.

### Limits

- It darkens the whole pixel, so direct light in a closed-in spot is dimmed too, and so are glass, portals and rain with what is behind them.
- The grid is 24 m. Buildings and trees do not hide any sky.
- Underground rooms in a landblock that also has buildings count as the inside of a building, so the pass stays on there.

### Depends on (Thwargle's code)

`UACETerrainPresenterComponent::NeedsExteriorTerrain` (dungeon or not), the fog values in `MPC_ACEWorldFog_v2`, the player's camera component. In this fork: the world pack and Terrain Shadows (section 15).

## 17. Far Lights

| | |
|---|---|
| Merged | 2026-12-20, client v185, in the commit that added this section |
| Changed | 2026-12-22, client v187, commit 8d27a54b1: every far light fitted to the client's own light where the two change over; smaller with distance, then a pinpoint; room lights by day; the lamps v187 lights with a scene light hand over too |
| Setting | `Far Lights` (`PersonalFarLights`), a check box after `Sky Visibility`, on AC++ Settings' Config page and in the options window. On by default; Defaults includes it |
| Needs | The world pack (section 15). Off in dungeons and with Classic rendering. The lights go as far as the far terrain is drawn, or as the loaded land with `Far Terrain` off |

### What it does

The client draws an object's flame only to 64 to 392 m from the camera, and lights the ground around 8 lamps within 35 m. With Far Lights, every lamp, fire and lit room past that shows as a point of light, dimmed by fog and distance. Near by, the client's own lamps light the ground out to 320 m, 32 at a time.

At the distance where the client's own light ends (its cut), the far light is fitted to its size, brightness and color. From there it gets smaller, as a real light does, until it is a pinpoint of one pixel that only gets fainter.

Flames show by day and by night, as the client's own do. Room lights show by day at 0.85 of their night level. Lights with no flame show at night only.

### The lights

- The places come from the world pack's `Lights` layer. One pass over the DAT files, once a session on a worker thread, adds what the pack does not have: each object's flame (place, size, color), the way of a room's light to the outside, and the flames of outdoor objects that have a flame script but no light (2,008 flames, 77 kinds). It took 0.59 s before those flames were added.
- A light is drawn at its flame's brightest point, not at the DAT light's place, which is 2.8 m off at the median. The color is that of the flame's particle pictures.
- Room lights show at the doors and windows they reach, from the outside only, so none shines through a wall or a roof. 6,921 of 16,939 openings have one.
- All lights are one mesh with one quad each, made again on a worker thread when the player enters another landblock. The material, `M_PersonalFarLights`, is additive and draws a small bright core and a round halo. It tests the depth at the light's middle, dims the light with the client's fog, and lets a share of the flames twinkle.
- The material is a file made by the commandlet `-run=PersonalFarLightsMaterial`. A test fails when the file and the code differ.

- A light with no flame that stands within 3 m of a flame has no far light of its own: the two are one lamp made of two objects, and the flame's far light is that of both.
- A light's own model does not hide it, up to 7.5 m in front of a flame.

### The fit to the near light

- Each kind of light the client draws was drawn twice by one camera at its cut: once with the client's own light, once with the far light. The size and strength of the core and the halo, the color, and how high the light sits were moved until the two were as close as they get.
- The result is in the kind table: `strength`, `size`, `height` and the core and halo values, with `tint` (a share for each color channel) and `lift` (meters up from where the DAT data puts the flame). A light the client draws nothing for has the look of the fitted kind nearest to it in color and size.
- A flame's core is upright, slim toward the tip, and has no edge.

### Smaller with distance

- A light has its true size by perspective down to `LowestSize`, 0.5: one pixel across. From there it is a pinpoint that gets fainter with the distance (`PinFade`), down to a least brightness (`PinStrength`) that hardly falls, so it is seen out to the far terrain's end. A room light has 0.7 of that least brightness.
- A pinpoint never starts brighter than the client's own light at its cut. Only a light the client draws hardly a trace of there keeps the least brightness, or it would not be seen at all.
- The client's own flames do not twinkle, so a far light does not at its cut: the twinkle comes in from there and is whole at twice the cut (`TwinkleFull`).

### The handoff to the client's flame

- A far light and the client's flame share one value. The far light is drawn at one less the share, the flame's particles and its point light at the share. It follows the distance over the last 15 m before the flame's cut, or takes 0.5 s where a flame comes or goes inside that band.
- The client adds its flames to the finished picture, but a far light is part of the scene, before the tone curve. The far light's share is therefore worked out in what the display shows, in the material, so that the two together stay as bright all the way.
- Since v187 the client lights placed torches, street lamps and colored sconces with one scene light from the object's setup, in place of a glow card. These lamps hand over at twice their flame's cut: street lamps at 256 m, wall torches at 128 m. The scene light takes the share too.
- That scene light is such a lamp's bright center near by, so the far light's core stays until it is on. Every other flame's core goes with the flame.
- The flame is tied to the client's script component by setup and place, within 0.3 m. That is what the marked lines are for.

### Near lights

Outdoors the feature sets the client's own variables `ace.FXLightMaxDistance`, `ace.FXLightBudget` and, as far as needed, `r.MinScreenRadiusForLights`, and gives them back in dungeons, in rooms with no view outside and when it is off. The doors' lights stay the client's, with their shadows; only their distance can be set.

### The values

`Data/Personal/FarLights.json` in the client's folder holds the global values and a table of 220 kinds of light (68 of them room lights), each with a strength, size, height, and a core and halo of its own. Nearly all of them are fitted to the near light. A kind that is not in the file has values worked out from its near flame. A value that is not in the file has the code's default.

| Value | Shipped |
|---|---|
| `NearLightDistance`, `NearLightCount` | 320 m, 32 |
| `DoorLightDistance` | 80 m (code default since section 18; 40 m, the client's own, before) |
| `DayStrength`, `DayHalo` | 1, 0.5 (code defaults): by day a flame's core is as at night, its halo half |
| `HandoffBand`, `HandoffTime` | 15 m, 0.5 s |
| `FogDimming`, `FogHalo` | 0.85, 1 |
| `FarDimming`, from `FarDimmingStart` to `FarDimmingEnd` | 0.5, 2,000 to 20,000 m |
| `LowestSize`, `PinFade`, `PinStrength` | 0.5, 1, 0.13 |
| `Twinkle`, `TwinkleSpeed`, `TwinkleShare`, `TwinkleFull` | 0.25, 1, 0.5, 2 |
| `RoomLights`, `RoomLightStrength`, `RoomLightHalo`, `RoomLightDay` | 2 (a room's own lights and those of the rooms next door), 0.5, 0.5, 0.85 |

Each is a console variable, `personal.FarLights.<name>`; `personal.FarLights.Draw` is the option. All are on the Development Dashboard's `Lighting` tab, where `Save` writes the file. Its first four sliders (strength, size, halo strength, halo size) act on every kind at once.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalFarLights.*` | The option, the variables, the rules, the math, the mesh |
| `Private/Personal/PersonalFarLightsSubsystem.*` | Loading, the work of each frame, the tuning commands |
| `Private/Personal/PersonalFarLightsReach.*` | The pass over the DAT files: room lights and their openings, flames |
| `Private/Personal/PersonalFarLightsFlames.*` | A flame's place, size and color from its emitters |
| `Private/Personal/PersonalFarLightsHandoff.*` | The share between a far light and the client's flame |
| `Private/Personal/PersonalFarLightsNear.*` | The reach of the client's lamps and door lights |
| `Private/Personal/PersonalFarLightsTable.*` | The kind table and `FarLights.json` |
| `Private/Personal/PersonalFarLightsMaterial.*` | The material's code and commandlet |
| `Unreal/Content/Personal/M_PersonalFarLights.uasset` | The material |
| T `Private/ACEScriptComponent.cpp` (6 marked lines) | The include, the object makes itself known, the share on the particles, the cut, the point light and the scene light |
| T `Public/ACEScriptComponent.h` (2) | The share, and whether a scene light stands in for the glow card |
| T `Public/ACERuntimeOptions.h` (1) | The option |
| T `Private/UI/ACEVideoSettingsWidget.cpp` (1) | Its check box in the options window |

### Measured

Offscreen at Holtburg, 1920x1080, RTX 5080. Runs differ by about 0.1 ms. Not measured in a packaged client.

| Case | GPU |
|---|---|
| Midday, off | 1.74 ms |
| Midday, on (2,166 sprites out to 43 landblocks) | 1.77 ms |
| Night, the client's near lights: 8 lamps at 35 m | 1.80 ms |
| Night, 32 lamps at 200 m, doors at 40 m | 1.93 ms |
| Midday since 2026-12-22, off | 1.76 ms |
| Midday since 2026-12-22, on | 1.96 ms |

- At the place with the most lamps, 64 lit lamps cost no more than the client's 8 that could be measured.
- In the first version, before the flames without a light were added: 10,977 sprites for the whole world, 6.8 MB of video memory; 2,626 sprites and 1.6 MB at 43 landblocks around Holtburg, made in 0.14 ms on the worker thread.

### Tests

`ACE.Personal.FarLights`, 19 tests: the rules and the math, rendered lights and flames against the math, the real world's lights, the handoff with a real lamp, the near lights and doors, the day rule, the kind table and its file, the options, and the material (file and code are the same). The drawn ones need a renderer. By name only, for the cost: `ACE.Performance.PersonalNearLights` and `ACE.Performance.PersonalFarLightsByDay`.

### Tried and removed

- A town glow: one soft disk of light over each landblock with many lights. It put an orb of light over every area. It was removed completely, with its options; its old keys in `FarLights.json` (`Glow`, `GlowStrength`, `GlowSize`) are ignored.
- Door lights without a shadow past a set distance, and weaker by day. Most doors are closed, so the lights without a shadow lit the ground outside.

### Limits

- 485 lights have no flame, and the client draws nothing for them. Their far light fades out at 100 m.
- A flame the client hides at once, as when the player enters a building, cannot fade; its far light comes back over half a second.
- Objects that only the server places, such as portals, campfires and the fires it puts in braziers, are not known before they arrive, so they have no far light.
- The fit is made for a window of 3440x1440. In a coarser picture, such as 1920x1080, the smallest lamps can be up to twice as bright far as near.
- When `Far Lights` is switched on while the camera stands still, the anti-aliasing can keep a hole in the middle of a light until the camera moves.

### Depends on (Thwargle's code)

`UACEScriptComponent` (`InitializeFromObject`, `ApplyParticleVisual`, `ShouldDegradeEmitter`, `TickParticleLights`), `UACEEffectLightSubsystem` and its `ace.FXLight*` variables, the door lights of `AACEEnvCellActor`, the fog values in `MPC_ACEWorldFog_v2`. In this fork: the world pack (section 15) and the far terrain's radius (section 2).

## 18. Load from the character

| | |
|---|---|
| Merged | 2026-12-20, client v185, in the commit that added this section |
| Setting | None: always on. `Fixed Shadows` is no longer an option (section 15); its row and saved setting are gone |
| Needs | Nothing. It does not depend on the Shadows level, `Far Lights` or any other setting |

### What it does

Everything that decides what is loaded, lit, heard or casts a shadow is measured from the character, not the camera. Zooming out or turning the camera no longer makes lamps, flames, grass, sounds or shadows come and go. How things are drawn stays with the camera: detail by size on the screen, the fog, the sky, fades by size, picking and markers.

Landblock loading, scenery, the far terrain, far scenery and far rooms were already measured from the character and are unchanged.

### The load center

- `PersonalLoadCenter::Location` gives the place every check below measures from: the pawn of the first player controller, or, without a pawn, the point the caller passes, which is the camera. So tests with no pawn, the login screen and first person behave as before.
- `CameraDistance` is how far the camera is from the character; 0 without a pawn and in the portal tunnel.
- `Added` is that distance in steps of 10 m, so the engine limits below are not set anew in every frame of a zoom.

### Measured from the character

| What | Where |
|---|---|
| The client's lamps: which are near enough, which win the count, and their fade, outdoors as in dungeons | T `ACEEffectLightSubsystem.cpp` |
| Flames and particle effects: the cut at each emitter's own distance, and the 42 m start of aura scripts | T `ACEScriptComponent.cpp` |
| Grass: made within 190 m, dropped past 210 m, its fade with it | T `ACETerrainPresenterComponent.cpp` |
| Far lights: the share between a far light and the client's flame, and the far core (section 17) | own |
| Door lights: strength by the character's distance, faded over the last 20 m, with `Far Lights` on or off; the engine's draw distance opened. `Door Light Distance`, 40 to 100 m, is 80 m by default | own |
| Shadow casters: buildings 800 m, creatures and props 1,200 m, trees and rocks 200 m, at every Shadows level | own |
| World sounds: started within 48 m; the listener is at the character, facing as the camera does, once the camera is 3 m away, and back at the camera under 2 m | T `ACEScriptComponent.cpp`, own |
| Plugin icons and plates: shown within 240 m | T `ACEPluginWorldPlate.cpp` |
| Far rings tied to the fog's end (far scenery, far rooms, room lights): from the weather's fog end, kept for this | T `ACESkyDomeActor.cpp`, own |

### Engine limits that grow with the camera's distance

The engine measures some limits from the view. With the camera far from the character, they cut things near the character. The camera's distance from the character is added to each:

- Lights small on the screen (`r.MinScreenRadiusForLights`): the limit is worked out for the lamps' and doors' reach plus the camera's distance, in every case, outdoors and in dungeons.
- The sun's shadow range: Low and Medium 100 and 300 m, High and Cinematic 1,050 m at cascade exponent 3, each plus the camera's distance. At High and Cinematic all loaded trees and rocks cast, as `Fixed Shadows` did when on. Classic rendering is unchanged.
- Trees and rocks drawn or not (576 to 960 m): plus the camera's distance.

Rooms only the camera sees still load on top of the character's rooms. That loads more, not less, and without it a room in view would be empty.

### Effect lights of cut emitters

A lit emitter that the client cuts by its own draw distance gave no light. Where an effect's steady lit emitters had a short distance and only short bursts remained, the ground light flickered on and off; portals showed it most. This was in Thwargle's client as well, within its 35 m lamp reach. Now a lit emitter cut by its distance keeps its light while another emitter of the same effect is drawn, at the emitter's place. An effect cut as a whole has no light, as before.

### Development Dashboard

- Free camera on the `Admin` tab (`personal.FreeCamera`): an own camera actor becomes the view target of the client's controller and flies with WASD and the mouse, E and Q or the mouse thumb buttons to rise and lower. The character stays put, and loading, lights, sounds and casters stay with it, so it shows this change. `Invert Mouse` (on) and `Hide Interface` switches; the Hide UI key works while flying. It turns off at a portal and at log off.
- Teleport to the Map's destination: a switch `Teleport on Destination Click` (a click on the destination's coordinates) and a button `Teleport to Destination`. They send `@tele <lat> <lon>`, only with the dashboard and for an outdoor destination.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalLoadCenter.*` | The load center, the steps, the listener |
| `Private/Personal/PersonalFarLightsNear.*` | Lamps small on the screen, the doors' lights |
| `Private/Personal/PersonalShadows.*`, `PersonalShadowsSubsystem.*` | Casters and the sun's range |
| `Private/Personal/PersonalFog.*` | The weather's fog end for the far rings |
| `Private/Personal/PersonalFreeCamera.*`, `PersonalAdminTeleport.*` | Free camera, Map teleport |
| T `Private/ACEScriptComponent.cpp` (7 marked lines) | The include, sounds, the flame cut (4); the effect light of a cut emitter (3) |
| T `Public/ACEScriptComponent.h` (1) | A test reaches the emitters |
| T `Private/ACETerrainPresenterComponent.cpp` (3) | The include, grass, trees and rocks |
| T `Private/Mods/ACEPluginWorldPlate.cpp` (3) | The include, icons and plates |
| T `Private/ACEEffectLightSubsystem.cpp` (2) | The include, the lamps |
| T `Private/ACESkyDomeActor.cpp` (1) | Keeps the weather's fog end |
| T `Public/ACERuntimeOptions.h`, `Private/UI/ACEVideoSettingsWidget.cpp` | `Fixed Shadows` removed (1 marked line each) |

Marked lines in Thwargle's files: 160 before, 175 after (17 added, 2 removed). At his next releases, the three effect light lines sit inside `TickParticleLights`; if that loop changes they are carried over by hand. The others are single calls at places that read the camera.

### Measured

No numbers. In the client: the frame rate is unchanged at normal zoom and lower at far zoom, because things near the character no longer unload there.

### Tests

`ACE.Personal.LoadCenter`: `Limits` (the fallback, the steps, the sun's range, the tree distance, lamps small on the screen, doors, the listener), `Lamps` (a pawn far from the camera outdoors with lamps and flames), `EffectLight`, `Rings`, `FreeCamera`, `AdminTeleport`. `ACE.Personal.Shadows.Rules` pins the casters from the character at every level. `ACE.Personal.FarLights` is unchanged but for the door light default.

### Limits

- Thwargle's test `ACE.Graphics.LegionsArtwork.Yaraq` counts grass around a camera 20 m from the pawn and fails when run with the AC2 files; his test is unchanged.
- More stays loaded at far zoom, which costs frame rate there.

### Depends on (Thwargle's code)

`UACEEffectLightSubsystem` (lamp selection and fade), `UACEScriptComponent` (`ShouldDegradeEmitter`, `TickParticleLights`, sound start), `UACETerrainPresenterComponent` (grass, trees and rocks, casters), `UACEPluginWorldPlate`, `AACESkyDomeActor` (fog end), the door lights of `AACEEnvCellActor`. In this fork: Far Lights (section 17), Fixed Shadows (section 15), the far rings (sections 5 and 6).

## 19. Far buildings and a cheaper far terrain

| | |
|---|---|
| Merged | 2026-12-21, client v185, in the commit that added this section |
| Setting | None of its own. Buildings follow `Far Terrain Objects` and `Hide Far Terrain with Fog`, rooms follow `Far Terrain Rooms`, the ground follows `Far Terrain` |
| Needs | The world pack (section 15) for buildings from the index. Until it is ready they come with their landblock, as before, out to the objects radius |

### What it does

- Far buildings no longer wait for their landblock, or for the trees and rocks around them. They come from the world pack's building index, so a town is there with the far terrain.
- Buildings are drawn out to 24 landblocks, each as far as its size shows. Before, they ended at `Far Terrain Objects Radius` (6 by default). Trees and rocks still end there.
- A building's rooms and door panels show only once the building itself is drawn.
- The far terrain's full-detail ground reaches 24 landblocks (8 before) and is kept in pieces while the player walks, so a landblock crossing no longer rebuilds all of it.

### The building index

- The pack's `Buildings` layer has all 6,979 buildings of 398 models, each with its place and rotation. `FPersonalFarBuildings` sorts them by landblock. No landblock is read for them.
- Far scenery (section 5) keeps the buildings of each landblock in a list of their own, apart from its units of trees and rocks. Missing buildings are made nearest first, before any tree. One whose model is still on a worker holds up no other.
- A building is a plain component with the client's shell mesh and material, as before. The handoff to the client's own buildings within 2 landblocks is unchanged.
- The size rule is that of far scenery: height x 400, about 4 pixels tall. The height is that of the mesh drawn; the bounds in the pack only decide whether a model is asked for, because they can be up to twice as tall.

### The reach by the exact ground

- Past its full-detail part the far terrain is smoothed, and a building at its true height would float or be buried there: just past the reach by 28 to 60 m at worst. So buildings end where the ground is exact, whatever their height.
- `UPersonalFarTerrainSubsystem::NativeReachCm` gives that distance from the player, from the ground that is on the screen now, also while the next one is being made. Without ground no far building is shown.
- At 24 rings buildings end 23.9 landblocks from the player and fade over the last fifth, from 19.1.
- One value in the far scenery shader tells apart what ends at the objects radius, what ends at the exact ground, and what stands in a building's openings. This is the marked line.
- The far lights' wall check (section 17) covers every building drawn and ends with them.

### Rooms

- Shell before rooms: `IsShellDrawn` is true once the renderer has the building, or while the client's own is shown. Far rooms and door panels wait for it, so no lit walls stand on their own.
- Every room behind an opening: a far building gets every room its openings list, out to 8 landblocks, so nothing shows through it. Around Holtburg, out to 6 landblocks, that is 259 rooms and 4,351 triangles, against 80 and 835 with the first room only.
- One piece an update: a worker prepares the meshes, and an update takes one new material or one mesh, every 25 ms while there is something to make.
- Rooms and panels reach 8 landblocks whatever the objects radius is. They are full for 7 and fade over the last one; room lights come in over the same stretch.
- Fog on rooms: by day a room has all of the fog from where the drawn fog starts, measured to the room's furthest part, and is updated every frame. It is set before the room is first drawn. At night a room has none, as before. No room is shown before the game time is known.

### Models made during loading

While the loading screen or the portal tunnel is up, the building models of the place ahead are made, nearest first, in slices of 4 ms a frame. A model's materials are made one at a time and its mesh in a later frame. Within 24 landblocks of three places these were 41 to 49 models, made in 1.0 to 1.2 s. What does not fit is made in play, within far scenery's budget of 1 ms.

### The ground in pieces

- The exact ground is cut into pieces of 4 x 4 landblocks on a fixed grid: 1,089 vertices and 51 KB each, 169 of them at 24 rings. A piece's heights and normals come from the world data alone, so it is the same wherever the player is, and it stays until the player is too far away.
- Past the pieces, one shell draws the blend band and the coarser ground. It is made again once per crossing, on a worker.
- `UPersonalFarGroundComponent` draws buffers that a worker has already filled. Which landblocks of a piece are drawn, and with which texture, changes with one render command. It is never occlusion culled.
- The old ground stays whole until all of the new one is there; then both change in one frame.
- Budget a frame for taking what the workers made: 1 ms and 1 MB, or 2 ms and 8 MB while there is no ground where the player is (login, portals). The change itself comes on top.

| Trigger | What is made |
|---|---|
| The player enters another landblock | One shell, and every fourth landblock a side of new pieces (13 at 24 rings) |
| Landblocks load or unload | Nothing: pieces show or hide them |
| The detail texture moves, or the fog's texture rings change | Nothing: pieces switch the texture. The shell only when the texture reaches past the exact ground (below 14 rings) |
| `Far Terrain Radius` | The shell |
| The reach | The shell, and the pieces that are new |

Before, each of the first three rebuilt the whole far terrain, so a crossing caused at least two rebuilds.

### Console

| Variable | Default |
|---|---|
| `personal.FarTerrain.DetailRings` | 24: rings of full-detail ground, and so the reach of buildings. 0: as far as the objects radius needs, 8 at least |
| `personal.FarWindows.RoomsDepth` | 0: every room an opening lists. 1: the first room behind each opening |

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalFarBuildings.*` | The index by landblock, the rules for buildings |
| `Private/Personal/PersonalFarSceneryBuildings.cpp` | The building part of `UPersonalFarScenerySubsystem`: the lists, the models, the loading screen |
| `Private/Personal/PersonalFarGroundComponent.*` | Draws the pieces and the shell from ready buffers |
| `Private/Personal/PersonalFarTerrain.*` | Changed: `DetailRing()` and its console variable |
| `Private/Personal/PersonalFarTerrainMesh.*`, `PersonalFarTerrainSubsystem.*` | Changed: pieces, the shell without them, the budget, the reach |
| `Private/Personal/PersonalFarScenery.*`, `PersonalFarSceneryPlacement.*`, `PersonalFarScenerySubsystem.*` | Changed: buildings apart from the units, the fades |
| `Private/Personal/PersonalFarRooms.*`, `PersonalFarWindows.h`, `PersonalFarWindowsSubsystem.*` | Changed: shell first, every room behind an opening, one piece an update, fog, the reach of rooms |
| `Private/Personal/PersonalFarLights.*`, `PersonalFarLightsSubsystem.cpp` | Changed: the wall check's end, where room lights come in |
| T `Private/ACEDatSubsystem.cpp` (1 marked line) | The two fades of the far scenery shader, from `PersonalFarScenery.h` |

Marked lines in Thwargle's files: 175 before, 176 after. It replaces two lines of his shader in `EnsureFarSceneryMaterialBase`, so it conflicts if he changes them.

### Measured

Offscreen, RTX 5080, 1920x1080, Far Terrain Radius 96, objects radius 6, running across a landblock every 0.4 s. "Before" is the commit before this one, with one rebuild a crossing, its best case.

| One crossing | Before | After, 24 rings |
|---|---|---|
| Game thread, Holtburg | 8.7 ms | 0.6 ms |
| Game thread, Shoushi | 8.6 ms | 0.7 ms |
| Game thread, mountains (`0xD924`) | 8.4 ms | 0.6 ms |
| Worker thread | 9 ms | 16 to 17 ms |
| Worst frame of the ground's work at 18 m/s, the fastest character | 14.2 to 14.4 ms | 0.1 to 0.2 ms |

- After a jump the ground is there in 25 to 33 ms, against 28 ms.
- Memory: 140 to 200 MB system and 44 to 76 MB video more with `DetailRings` 24 than with 0, the ground's reach before. The ground's own buffers are 12 MB of it; the rest was not split up.
- The ground's GPU time does not show at any reach (0.05 ms or less).
- Buildings drawn at 24 rings: 294 at Holtburg, 387 at Shoushi, 145 in the mountains, of 41 to 47 models.
- Buildings within 3 landblocks were there 0.8 to 1.1 s after the far terrain, against 4.2 to 4.5 s, with no model made during loading. Measured on an earlier build of this change, which had a longer reach.
- No building stands off the ground: 0.00 m over all 6,979, at their place and four corners, at every reach and in every frame while pieces arrive.
- In a packaged client: running across landblocks hitches noticeably less than before.

### Tests

- `ACE.Personal.FarTerrain`: new `Pieces`, `PieceSeams` and `PiecesPicture` (the pieces against one mesh, no pixel differs).
- `ACE.Personal.FarScenery`: new `BuildingIndex`, `Buildings` (drawn with the landblock not placed, rooms after the shell), `BuildingGround`, `BuildingsStand` (nothing off the ground) and `BuildingLights`; `Placement`, `Rules`, `Draw` and `Fade` changed.
- `ACE.Personal.FarWindows`: the room rules changed for the shell, the rooms behind an opening and the fog; new `RoomsClosed` (no opening shows through a building, but for a known list).
- By name only, for the cost: `ACE.Performance.PersonalFarBuildings` and `ACE.Performance.PersonalFarGround`.

### Limits

- Nothing far is shown before the player's own landblock and the far terrain's data are there.
- Past 8 landblocks a building's openings are open, as before.
- With `Far Terrain Objects Radius` above 7, the ground past the exact part is coarser than it was at the same setting, but never coarser than at the default.
- A jump made while a crossing is still being built waits for that one first, some tens of ms.
- The pieces keep their memory when `Far Terrain` is switched off, as the old shell did.
- The first use of a tree or rock model still costs up to 40 ms once.

### Depends on (Thwargle's code)

`UACEDatSubsystem`: `EnsureFarSceneryMaterialBase` and its `FarSceneryLimits`, `GetFarSceneryMaterial`, `RequestSetupMesh`, `FindSetupMesh`, `GetOrCreateSetupStaticMesh` and its cache key, `BindSetupStaticMeshMaterials`, `GetOrCreateBuildingShellMaterial`, `GetRuntimeFogCollection` (`FogStart`), `EnsureAceLandMaterialBase`, `RegisterLandSky`; the order of a landblock's buildings in its info file. In this fork: the world pack (section 15), the far terrain and its texture (sections 2 and 3), far scenery (section 5), far rooms (section 6), Far Lights (section 17).

## 20. Stress route (a measuring tool)

| | |
|---|---|
| Merged | 2026-12-24, client v187, in the commit that added this section |
| Settings | None. Two console variables for measuring: `personal.StressRoute.Run <route>` and `personal.StressRoute.TestHitch <ms>` |
| Needs | An admin character with a Run skill of exactly 800, no vitae and little burden, on a server of one's own. It runs in the packaged client or with `-game` |

### What it does

- One command moves the character along a fixed route through heavy landblocks, then teleports it to crowds of creatures and stands there, and writes every frame's times. Two runs of the same package can then be compared, before and after a change. Nothing runs until the command is given.
- The route of the first baselines, `dereth1`: 8.7 km at 23.4 m/s, 60 or 61 landblock crossings, 92 buildings, 13 landblocks of flat land and then hills, then three pens of 100 creatures (melee, with particles, casters) for 30 s each. A run takes about 6 minutes on the way and 9 in all.

### How it works

- **Movement:** the character is moved by the client's own bound run and turn keys, pressed and let go by the tool, so prediction, collision, the packets to the server and all loading are those of play. The speed is the fastest a character can run: run rate 4.5 (18 m/s) times the character's size.
- **Steering:** the character heads for the place 9 m ahead on the route. Held up by a creature, it goes back and to one side, further each time. A run fails, and says where, when it is held up for good, 8 s behind the timetable or 30 m off the route.
- **Times:** a ticker after the world's tick records for every frame its length, the engine's game, render, RHI and GPU times, the place, the landblock and the leg. Loading screens are counted apart. For frames over 20 ms the client's own timers are kept too.
- **Marks:** each crossing, teleport and arrival is a mark, also written to an Unreal Insights trace as a bookmark, so that a long frame has a place and a cause.
- Vertical sync and the frame limit are off during a run and put back after it.
- **Files,** in `Saved/Personal/StressRoute/<route>_run`: `frames.tsv`, `marks.tsv`, `numbers.tsv` (median, 99%, 99.9%, frames over 20 and 50 ms for each leg) and `worst.tsv`. The route is `Saved/Personal/StressRoute/<route>.tsv`: lines of `point <east> <north> <height> <stretch>` and `pen <name> <cell> <x> <y> <z> <seconds>`, split by tabs.

### What the package can capture

The package is a Development build: the engine's times for each frame, the client's own timers and Unreal Insights traces (`-trace=cpu,frame,bookmark,loadtime`) all work in it.

### How far it can be trusted

- Two baselines of one package, three runs of each of two settings profiles: none of 202 measures worse, no new place with a long frame.
- `personal.StressRoute.TestHitch 30` makes the game thread sleep 30 ms at five crossings. Compared by place, all five are found and nothing else. In the counts alone they disappear.
- Thresholds: twice the difference between the two baselines, or the largest difference between any two halves of their six runs where that is more, with a floor: median 0.10 ms, 99% 0.30 ms, 99.9% 2 ms, frames over 20 ms 6 to 8, over 50 ms 2, and more than 2 new places with a long frame.
- The first run after hours of idling is colder. The middle of three runs absorbs it.

### What the first baselines showed

Client v187, packaged, the middle of three runs, the route without the crowds:

| Settings | median | 99% | 99.9% | > 20 ms | > 50 ms |
|---|---|---|---|---|---|
| A first start's | 3.73 ms | 4.80 | 16.6 | 75 | 12 |
| Far terrain, shadows and the rest on | 4.66 ms | 7.13 | 17.4 | 63 | 11 |

- The long frames come at the same places in every run, one to two seconds after a crossing. The largest (141 ms) are terrain textures uploaded in one frame, 13 to 37 of them, and the frame after waits as long again.
- Crowds do not make long frames. 100 creatures with particles cost 6 ms on the game thread and on the render thread, other crowds about 2.

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalStressRoute.h/.cpp` | The route file, steering, the marks and the numbers; no state |
| `Private/Personal/PersonalStressRouteRun.cpp` | The run, its two console names and the files it writes |
| `Private/Tests/Personal/PersonalStressRouteTests.cpp` | `ACE.Personal.StressRoute`, 4 tests: the route file, steering at every frame time, the numbers on a known series, the marks |
| `Private/Tests/Personal/PersonalStressRouteSurveyTests.cpp` | `ACE.Measure.StressRouteSurvey`, by name only: the world's counts and obstacles, for making a route |

No edit in Thwargle's files. The script that starts the client, repeats the runs and compares them is not in the repository.

### Depends on (Thwargle's code)

`ACEInputBindings::LiveKeyboardKey`, `AACEPlayerController::TryGetLocallyPredictedPosition`, `UACEClientSubsystem` (`GetRunRate`, `IsInPortalSpace`, `GetPlayerPosition`), `ACEProfiling::DescribeLastFrame`, the server commands `@teleloc`.

## 21. Landblock crossings without hitches

| | |
|---|---|
| Merged | 2026-12-24, client v187, in the commit that added this section |
| Setting | None: always on, on desktop |
| Needs | Nothing. A graphics interface that does not take textures from worker threads makes them one after another on the game thread instead |

### What it does

- Running across a landblock border no longer stops the picture. Before, a frame of up to 146 ms came one to two seconds after many crossings, and the frame after it took nearly as long.
- Nothing looks different: a landblock appears when all of its ground is there, and what covers its place until then is what covered it before.

### What caused the long frames

- **The ground textures of a landblock, all in one frame.** A landblock is placed whole, and placing it made every ground texture that its neighbors do not share: 13 to 37 of 1024 x 1024, 5.3 MB each with mips, about 3.4 ms each to unpack and upload on the game thread. The time limit for placing landblocks (4 ms a frame) is checked between two landblocks, not inside one.
- **The frame after it** waited for the graphics card to take the uploads: 103 ms for 28 textures.
- **The engine's upload memory,** seen once the first cause was gone. The engine sends textures through a piece of 32 MB. A burst past that takes another 32 MB from Windows and gives it back afterwards, and the graphics card stands still for both, 13 to 34 ms each time.
- **Trees and rocks:** 5 to 9 landblocks come near enough for theirs at a crossing, and all read their lists in the same frame, about 3 ms each.
- **Far scenery after a teleport:** every object type new to it was measured in one frame, and meshes the client had let go of were all made again in one frame.

### Ground textures off the frame

- `PersonalLandTextures::Ready` is asked before the terrain presenter places a landblock. As long as a ground texture is missing the answer is no, and the missing ones are asked for. The presenter asks again by its own retry.
- `UPersonalLandTexturesSubsystem` holds what is asked for, by the ground's palette code. Workers unpack the mips and create the texture on the graphics card (`RHIAsyncCreateTexture2D`), nearest the character first. Once it is copied, the frame makes the material, and the client's own texture object takes the finished texture (`PersonalLandTextures::Adopt`) in place of uploading its own.
- The texture has the size, mips, format and sampling the client's own upload gives it at every texture quality. If anything does not agree, the client's own upload is used.
- **Limits at play:** 1 ms a frame for the materials (at least one is made), 2 workers, and at most 4 textures on their way, each counted until 3 frames after its copy. Four of 5.3 MB stay under the engine's 32 MB; with 3 workers and no such limit the waits came back.
- **Behind a loading screen:** 8 ms a frame, 5 workers and no limit on the way, since nothing is seen and the screen should end soon.
- A texture that nobody has asked for in 2 seconds is let go. A ground material that cannot be made does not hold its landblock up: it is placed without it, as the client does by itself.

### Trees, rocks and far scenery

- `PersonalLandScenery::Later`: one landblock a frame reads its list of trees and rocks. The others wait by the client's own flag for a list that is not ready. Not behind a loading screen.
- Far scenery (section 5): new object types are measured within the time a frame has for far scenery (`personal.FarScenery.BudgetMs`), the rest in the next frames; the groups that need them wait. A mesh the client has let go of is noticed and made again one at a time, and held until its group is built.

### Measurements

The stress route (section 20), packaged client, the middle of three runs, without the crowds:

| Settings | | median | 99% | 99.9% | > 20 ms | > 50 ms | worst frame |
|---|---|---|---|---|---|---|---|
| Far terrain, shadows and the rest on | before | 4.66 ms | 7.13 | 17.4 | 63 | 11 | 146 |
| | after | 4.67 ms | 6.61 | 12.4 | 7 | 0 | 27 |
| A first start's | before | 3.73 ms | 4.80 | 16.6 | 75 | 12 | 140 |
| | after | 3.75 ms | 4.73 | 11.1 | 7 | 0 | 32 |

- 24 and 22 places with a long frame are gone, none is new.
- 989 landblocks were placed in each run, none with ground without its texture, and every ground texture was made by a worker.
- From a crossing to the last landblock placed: 1.98 s before, 1.89 s after (median). Memory is unchanged.
- Standing still at six places, pictures with and without the change do not differ in a pixel.

### Console variables

For measuring only; they are not saved.

| Name | Default | What it does |
|---|---|---|
| `personal.LandTextures.Queue` | 1 | 0: every ground texture in the frame its landblock is placed, as before |
| `personal.LandTextures.Budget` | 1 | Milliseconds a frame for ground materials at play |
| `personal.LandTextures.Workers` | 2 | Ground textures unpacked at the same time at play |
| `personal.LandTextures.OnTheWay` | 4 | Ground textures on their way at play; 0: no limit |
| `personal.LandTextures.Log` | 0 | 1: logs for each landblock when its ground was complete, and for each teleport how long it took |
| `personal.LandScenery.Slice` | 1 | 0: all landblocks read their trees and rocks in one frame, as before |
| `personal.StressRoute.Pictures` | empty | Pictures on the stress route after the crossings into the landblocks named, or `pens` |

### Files

| File | Role |
|---|---|
| `Private/Personal/PersonalLandTextures.h/.cpp` | The queue of ground textures, its limits and the hand-over to the client's texture |
| `Private/Personal/PersonalLandScenery.h/.cpp` | One landblock a frame reads its trees and rocks |
| `Private/Personal/PersonalFarScenerySubsystem.h/.cpp` | New types and lost meshes a few a frame |
| `Private/Personal/PersonalStressRouteRun.cpp` | Counts landblocks with ground without its texture; pictures along the route |
| `Private/ACETerrainPresenterComponent.cpp` (T) | 2 lines: the include and the question before a landblock is placed |
| `Private/Dat/ACELandTextureMipProvider.cpp` (T) | 2 lines: the include and the finished texture in place of `UpdateResource` |
| `Private/ACELandblockActor.cpp` (T) | 2 lines: the include and the turn in `TryQueueRegionDesc` |
| `Public/ACEDatSubsystem.h` (T) | 1 line: `HasLandMaterial` |

The marker is `// personal: crossing-hitches`.

### Tests

`ACE.Personal.CrossingHitches`: `Queue` (order, limits, what is let go), `Place` (a landblock is placed only with all its ground), `Texture` (every mip, the format and the sampling equal the client's own), `Scenery` (one list a frame), `Far` (new types and lost meshes) and `NoMaterial` (a material that cannot be made holds nothing up).

### Limits

- Classic rendering's coarse outer rings still make some ground textures on the game thread.
- The frames right after a teleport are much as they were: what is left there is not ground.
- Creatures and people that arrive in a town still take 25 to 34 ms in one frame at times. That is over half of what is left on the route.
- The first use of a far object type can still take about 27 ms once.

### Depends on (Thwargle's code)

`UACETerrainPresenterComponent` (`SyncAroundCell` and its retry, `LoadRadius`, `IsLandblockSpawned`), `UACEDatSubsystem` (`FindLandblockMesh`, `GetOrCreateLandMaterial` and its `LandMaterialCache`, `IsInPortalSpace`, `CollectRegionScenery`, `RequestSetupMesh`, `GetOrCreateSetupStaticMesh`), `FACETerrainBlendCache` (`FBlend`, `UploadMips`, `CopyMip`), `UACELandTextureMipProvider::CreateTexture` and `UACEWorldTextureMipProvider::GetResourcePostInitState`, `AACELandblockActor` (`TryQueueRegionDesc`, `bRegionDescCollectPending`).

## Abandoned

Kept so the same idea is not tried again without new information.

### Fog Distance slider

Built and dropped on 2026-11-12, never merged.

What was built: option `PersonalFogDistance` (1 to 8). The fog end was multiplied by the slider and limited to the edge of the drawn terrain, with a later cap that kept 35% fog where loaded terrain ends (`personal.FarFog.SeamFog`). Code in `Private/Personal/PersonalFarFog.h/.cpp`, one line in `AACESkyDomeActor::UpdateFog`.

Why it was dropped: it made the picture worse.

1. Less fog exposed the flat-colored far terrain and the join with loaded terrain.
2. The fog is linear, so the sea got almost no fog and then a thin bright band at the horizon.
3. Night is dark mostly because of the dark fog; thinning it made loaded and far terrain too bright at night.
4. The seam cap left the slider with no effect in clear weather.

Retail fog depends on weather, time of day and color at once, so one multiplier cannot work. Replacing the fog with Unreal's was rejected: the client disables the exponential height fog because it never reached the emissive DAT materials.

## Since v159

Thwargle's release v159 (82391a7e, 2026.11.17.159) contains the changes above (pull request #1) and changes some of them. Release v160 (7e9348e5, 2026.11.18.160) changes none of them. Both were merged into `gvbz` as b5abfd700; under `Unreal/` the branch then matched Thwargle's `master`, until the Development Dashboard (section 7). Line numbers in the sections above are for 156bdf587 and may now be off.

- Options window: the far terrain check boxes (`Far Terrain`, `Far Terrain Objects`, `Hide Far Terrain with Fog`, `Far Terrain Rooms`, `Far Terrain Textures`, `Far Terrain Horizon`) are plain check boxes applied with Apply, and Defaults and Reset include them. Apply rebuilds the sky when `Far Terrain Horizon` turns on or off (this was in `UPersonalOptionCheckBox`). Labels, keys and defaults are unchanged.
- Far scenery: `Far Terrain Objects Radius` runs from 3 to 24 (was 3 to 8), default 6. Past ring 8, units are at least 4 x 4 landblocks. Never built past the far terrain radius.
- Far terrain rooms and door panels: limited to ring 8 (`PersonalFarScenery::InteriorRings`).
- Far terrain: the shell is at full 24 m detail out to the objects radius (`SceneryRadius` in `PersonalFarTerrainMesh::Build`). The 100 cm `LandDepthBias` is gone; the shell is placed 1 cm lower. Its materials are registered with `UACEDatSubsystem::RegisterLandSky` (brightness, and with the AC2 sky, cloud shadows and a tint). New `VisibleRadius()`.
- Sky horizon: new `PersonalSkyHorizon::IsEnabled()`. Thwargle's new horizon band (fog color below eye level) is drawn under the extended stars when the option is on and no cloud layer shows.
- Camera options: unchanged.
- Fog, for all players: the fog end follows the drawn area. With the far terrain off, full fog at the edge of the loaded terrain; with it on, clear-weather fog (2,400 m and more in the DAT) reaches up to 4 times as far, up to the edge of the far terrain.

### v161

Thwargle's release v161 (670bc29d, 2026.11.18.161), merged into `gvbz` as bb8d321d3 with no conflicts. Under `Unreal/` the branch still matches Thwargle's `master`. Changes to the features and the fog:

- Far scenery: objects fade out over the last 20% of the objects radius and of each object type's size limit, with a dithered (temporal) fade, in five new far scenery materials (`GetFarSceneryMaterial`, `MPC_ACEFarScenery_v1`). The radius edge follows the player's position, not the camera. Console variable `personal.FarScenery.Fade` (1; 0 turns the fade off for comparison). One extra ring of landblocks is prepared hidden past the radius and one more is kept (at radius 8: 352 landblocks instead of 280). Cull distances cover the whole object bounds.
- Far terrain rooms and door panels: use the far scenery materials with the radius fade only.
- Far terrain: the shell keeps full detail out to the objects radius plus one ring, then blends heights toward the next coarser level over a band of 4 landblocks (levels 1 and 2) or 8 landblocks (coarser levels), so ridges no longer jump when the shell is rebuilt. More vertices (about 62,000 to 96,000 at radius 96). New `FogCoverageDistanceCm`: the fog limit is measured from the camera to the edge of the shell actually drawn, one cell inside it.
- Fog, for all players (`UpdateFog`): with the far terrain on, Clear and Sunny forecasts keep the 4 times longer fog through dusk and night; other weather keeps the earlier rule. With the imported AC2 sky, the fog end is at least the AC2 palette's own value (1,500 m at dusk instead of AC1's 800 m). With the far terrain off: unchanged.
- Imported AC2 sky: the fog color is the AC2 fog color only (no longer tinted by the sky dome, and no night rain tint); cloud shadows on the land follow the opacity of the drawn cloud layer (`M_ACELandLit_v42`); the AC2 moon is turned and sized to match the AC1 moon.
- Unchanged: the horizon band, the shell's 1 cm drop, the objects radius range (3 to 24), the options window rows, the camera.
- New tests: `ACE.Personal.FarScenery.Fade`, `ACE.Personal.FarTerrain.LODMovement`, `ACE.Personal.FarTerrain.Coverage`.

### v162

Thwargle's release v162 (ab8ad50d, 2026.11.19.162), merged into `gvbz` as e487d6799. No change to the fork's features.

- One conflict, in `ACEPluginSubsystem.cpp`: v162 adds the new `client_messaging` permission to both permission lists, and a line that allows it only from plugin API 2. The Development Dashboard's two `dev_tools` lines stay in front of the two lists; v162's lines are unchanged. The dashboard's marked lines are now `ACEPluginSubsystem.cpp` 459 and 464 and `ACEPluginPublicAPI.cpp` 7, 312 and 318.
- Unity build (7b94a2e84): v162's new `ACEPluginClientBus.cpp` and `ACEPluginClientMessaging.cpp` keep their helpers (`S`, `Encode`, `Name`, `Available`) directly in an anonymous namespace. In a unity build they share a file with the other `Mods/` files and clash with their helpers, so a clean build stops with errors. `gvbz` puts them in a namespace named after the file (`ACEPluginClientBusPrivate`, `ACEPluginClientMessagingPrivate`) and pulls them in per function, as the other `Mods/` files do. Marked `// personal: unity-build`; no change in behavior.

### v163

Thwargle's release v163 (93209864, 2026.11.20.163), merged into `gvbz` as a050fb43a. No change to the fork's features; the Development Dashboard's marked lines keep their v162 line numbers.

- Unity build: v163 gives the helpers in `ACEPluginClientBus.cpp` and `ACEPluginClientMessaging.cpp` their own names (`BusString`, `EncodeBusMessage`, `ClientMessageString`, `IsClientChannelName`, `ClientMessagingAvailable`), so they no longer clash with the other `Mods/` files. Both files were taken as in Thwargle's client, so the v162 fix (7b94a2e84) is gone and the two files match Thwargle's `master`.

### v164

Thwargle's release v164 (f5bf3592, 2026.11.23.164), merged into `gvbz` as e0ae3c2c. It includes pull request #2 (merge 72d38848): Max Fog Distance and the horizon band opacity (section 8), unchanged. No other change to the fork's features.

- Two conflicts, next to the fog distance lines that both sides had: the fog color and light direction includes in `ACESkyDomeActor.cpp` and the fog color line in `ACELegionsSkyTests.cpp`. Both were resolved with the `gvbz` lines.
- Under `Unreal/` the branch differs from Thwargle's `master` by the Development Dashboard (section 7), Fog Colors by Weather and Smooth light direction (sections 9 and 10) and the macOS build (section 11). The dashboard's marked lines are now `ACEPluginSubsystem.cpp` 470 and 475; the fog color lines in `ACEVideoSettingsWidget.cpp` are now 207 and 208.

### v165 and v166

Thwargle's releases v165 (edee68cb, 2026.11.23.165) and v166 (a14add62, 2026.11.24.166), with his test commit 7e0abbd3, merged into `gvbz` as f76d5bcf. No change to the fork's features.

- One conflict: v166 moves the plugin manifest checks from `Discover()` into `ParsePluginManifest` in `ACEPluginSubsystem.cpp`. The Development Dashboard's two `dev_tools` lines moved with them (now lines 457 and 462).
- v166 no longer packages or loads the bundled plugins; plugins come from the Plugin Manager or `Saved/ClientPlugins/Installed`. The Development Dashboard stays in `ClientMods/devdash`, where its tests find it; a packaged client gets a copy in `Saved/ClientPlugins/Installed/devdash`.

### v167 to v179

Thwargle's releases v167 (8f617fcd, 2026.11.24.167) to v179 (c0388493, 2026.12.09.179) merged into `gvbz` as 33e0a51f. No change to the fork's features.

- One conflict: v168 puts the imported AC2 sky check box and the AC2 artwork check boxes below the Legions import row in `ACEVideoSettingsWidget.cpp`, where `Fog Colors by Weather` and `Fog Color Saturation` were. Both are kept; the two fog color rows now come after the AC2 artwork rows (lines 222 and 223).
- His changes to the merged far terrain features: AC2 artwork in the far terrain (v168, v169), far scenery that loads near objects first (v170), the far terrain off while classic rendering (Alt+V) is on (v174), and fog, horizon clouds and distant terrain closer to retail (v175).
