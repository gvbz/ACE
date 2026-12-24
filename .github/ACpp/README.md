# AC++

## Introduction

AC++ is a completely revamped user interface for the AC:Unreal client. The intent of this project is to bring Asheron's Call up to modern RPG standards so it can be enjoyed by the average new player. Quality of life previously provided by plugins is replaced by built-in features one would come to expect in 2026. Things like a compass, mapping, inventory management, easily finding objects in the world, are some of the many features included. AC is a complex game, and it has a massive information problem, so hopefully players find some of the tools in this interface useful for navigating that.

We wanted to keep the original look as much as possible, but make it feel and play like a new game without needing a suite of plugins. Automation has always been a part of Asheron's Call and is almost necessary for end game play, but in its old format, is an absolutely terrible new player experience.

MMOs like Aion 2, and single player games like Factorio, have proven that automation systems can be enjoyed by the average person. The customizable buttons on the shortcut menu are an attempt at that. What they do is break down actions previously done by plugins like vTank, for example auto buffing, into smaller functions the player can place on their shortcut bar, and either manually press or autocast. This helps drip feed automation and gives it some more user interaction and feedback. A friend once asked me, why is it necessary to download an entire unattended combat macro plugin to summon your pet every 45 seconds?

Get ready for a trip, because right click, shift and even ctrl if you get down that way, are all your friends now.

## Development

The next development steps will be integrating native automation tools like Rynth and getting a Utility Belt style command line and expression system implemented to further expand the macro buttons. The features and functionality in this interface are the culmination of decades worth of community development, from Aunrela's Defective hotkeys, to Advis’ beautiful Oracle of Dereth cantrip pages. None of this would be possible without the incredible Asheron’s Call community. Massive shout to Thwargle for developing the AC:Unreal client and bringing it to a place where it can be modified with modern day tools, and a big thanks to the ACCPP community for keeping that sweet data alive.

## Important Notes

Plugins like Waypoint, Third Eye, Action Deck and Global Inventory are disabled so they do not conflict with the matching system in the interface. UCM and all other Lua based plugins are still functional.

The keyboard binds have changed significantly from retail AC, and the intent is to use a newer client with mouse look enabled. Defaults have been provided for what we felt was the best modern gameplay experience. Scaled window layouts have also been provided for 1080p, QHD, UWQHD and 4K monitors.

Pictures are from the client at 3440x1440 and 100% Interface Scale.

## Contents

1. [Getting started](#getting-started)
    - [How to install](#how-to-install)
    - [How to enable or disable](#how-to-enable-or-disable)
    - [Interface layout](#interface-layout)
    - [Moving and arranging windows](#moving-and-arranging-windows)
    - [Status bar](#status-bar)
    - [Plugin bar](#plugin-bar)
    - [Notices](#notices)
2. [Main windows](#main-windows)
    - [Target window](#target-window)
    - [Main menu window](#main-menu-window)
    - [Community](#community)
    - [Spells](#spells)
    - [Character](#character)
    - [Quests](#quests)
3. [Inventory](#inventory)
    - [Backpack page](#backpack-page)
    - [Selecting items](#selecting-items)
    - [Moving and using items](#moving-and-using-items)
    - [Marks on a slot](#marks-on-a-slot)
    - [Item menu](#item-menu)
    - [Packs](#packs)
    - [Main pack's window](#main-packs-window)
    - [Sort](#sort)
    - [Protected items and packs](#protected-items-and-packs)
    - [Give Selected and Give All](#give-selected-and-give-all)
    - [Auto Combine and Recharge Equipment](#auto-combine-and-recharge-equipment)
    - [Autopack](#autopack)
    - [Global Inventory](#global-inventory)
    - [Hover Descriptions](#hover-descriptions)
4. [Shortcut Menu](#shortcut-menu)
    - [Slots](#slots)
    - [Macros and functions](#macros-and-functions)
    - [Element Changer](#element-changer)
    - [Missile weapons and ammunition](#missile-weapons-and-ammunition)
    - [Auto Buff](#auto-buff)
    - [Recovery](#recovery)
    - [Summon](#summon)
    - [Auxiliary Menu](#auxiliary-menu)
5. [Combat](#combat)
    - [Combat bar](#combat-bar)
    - [Scrolling Combat Text and health bars](#scrolling-combat-text-and-health-bars)
    - [Out-of-range shading](#out-of-range-shading)
    - [Vitals](#vitals)
6. [Chat](#chat)
    - [Chat windows](#chat-windows)
    - [Chat filters](#chat-filters)
7. [Map, Compass and Find Target](#map-compass-and-find-target)
    - [Map page](#map-page)
    - [Atlas page](#atlas-page)
    - [Compass](#compass)
    - [Find Target](#find-target)
    - [Wiki window](#wiki-window)
8. [Vendor, trade and loot](#vendor-trade-and-loot)
    - [Vendor](#vendor)
    - [Trade](#trade)
    - [Salvage](#salvage)
    - [Loot](#loot)
    - [Examine](#examine)
    - [House, barber and chess](#house-barber-and-chess)
9. [Settings](#settings)
    - [Pages](#pages)
    - [User Interface Options](#user-interface-options)
    - [Keybinds](#keybinds)
    - [Default keys](#default-keys)

## Getting started

### How to install

Release available soon.

### How to enable or disable

AC++ is on by default on first install. Toggle it with the `AC++` entry in Plugin Manager.

| State | Result |
|---|---|
| On | AC++ windows and AC++ keys. Waypoint, Action Deck, Third Eye and Global Inventory plugins turn off |
| Off | Retail windows and retail keys. Those plugins return to their earlier state |

- Setting is remembered. Turned off stays off.
- Cannot switch while a vendor, trade, loot, salvage or house window is open. While the Keybinds page is open, the switch waits: AC++ is switched once the page closes.

**First start.** Client picks a window layout to match the screen. Chosen once.

| Screen | `Interface Scale` | `Chat Font Size` |
|---|---|---|
| 1080p | 80% | Medium |
| QHD | 90% | Large |
| UWQHD | 100% | Large |
| 4K | 120% | Extra Large |

Other screen sizes: 21:9 or wider gets the UWQHD layout. Others get the layout closest in height. All windows can be moved afterwards.

### Interface layout

![Whole screen](images/screen.jpg)

| | Piece | Purpose |
|---|---|---|
| 1 | Compass | Round map around the character. Coordinates and destination below |
| 2 | Chat | Main chat window. Opens up to four more chat windows |
| 3 | Plugin bar | Client plugins |
| 4 | Shortcut Menu | Slots for items, spells, attacks and macros. 1 to 4 rows, 8 pages |
| 5 | Status bar | Seven signs: link, spells in effect, vitae, burden, chess, log off |
| 6 | Vitals | Health, stamina and mana |
| 7 | Target window | Selected target, combat stance, gems for the main menu window |
| 8 | Auxiliary Menu | Server shortcuts 1 to 16 |

### Moving and arranging windows

Interface starts locked. Windows only move with Left Control held.

| Goal | Steps |
|---|---|
| Move a window | Hold Left Control, drag |
| Size a window | Hold Left Control, drag an edge |
| Unlock interface | Press `Lock Interface` gem on the Compass ring: ![](images/ic_lock.png) Lit while locked |
| Skip snapping once | Hold Shift while dragging |
| Close most recently opened window | Escape. Pinned windows stay |
| Hide everything | `Hide UI`, Alt+X. Press again to show |

- **Left Control** is the `Quick-Show Pinned Windows (Hold)` command. Rebind on Settings, Keybinds. Never without a key: cleared, it returns to Left Control.
- **Unlocked:** plain drag moves and sizes windows. Pinned windows and chat windows still need Left Control.
- **Snapping:** windows snap to each other and to screen edges. Dragging a window moves that window only. Snapped windows stay together when the screen size or `Interface Scale` changes. Toggle with `Snap Windows`.
- **Pin:** pin button on the Shortcut Menu and plugin bar: ![](images/ic_pin.png) Hides head and frame, leaves the slots. Hold Left Control to show pin and close buttons again. Escape does not close pinned windows.
- **`Keep UI windows on screen`:** Settings, Config. Stops windows being dragged off screen.
- **`Hide UI`:** slot keys, movement, combat and camera keys still work. Automation keeps running. Chat and window keys, Escape and `Examine Selected Object` do nothing.

### Status bar

![Status bar](images/status_bar.png)

Seven signs, left to right. Click a sign to open it.

| Sign | Color | Click |
|---|---|---|
| ![](images/ic_status1.png) `Link Status` | Green. Yellow after 5 seconds without server contact, 2% packet loss or 300 ms ping. Red after 20 seconds, 10% or 1,000 ms | Opens Link Status window: packet loss and ping |
| ![](images/ic_status2.png) `Beneficial Spells in Effect` | Blue while active | Opens effects window, beneficial spells |
| ![](images/ic_status3.png) `Harmful Spells in Effect` | Red while active | Opens effects window, harmful spells |
| ![](images/ic_status4.png) `Vitae` | Rose while character has vitae | Opens vitae page |
| ![](images/ic_status5.png) `Character Information` | Burden: green under 100%, yellow from 100%, red from 200% | Opens Character section |
| ![](images/ic_status6.png) `Chess` | Lit during a game | Opens chess window |
| ![](images/ic_status7.png) `Log Off` | | Logs out. Asks for confirmation |

![Link Status window](images/link_status.png) ![Effects window](images/effects.png)

**Link Status window.** Meaning of the three colors, packet loss over the last 10 seconds, and ping.

**Effects window.** Spells in effect, strongest of each kind, with time left. Click a row for the spell description. Drag bottom edge to size.

### Plugin bar

Client plugins as icons. Plugin Manager first.

| Action | Result |
|---|---|
| Click icon | Opens or closes that plugin window. Open plugins show a gold outline |
| Drag icon | Changes order. Needs Left Control or unlocked interface |
| End buttons | Minimize and pin the bar |

### Notices

Short yellow messages at top center of the screen. Up to four lines. Each shows for 4 seconds, then fades. Examples: `Coordinates copied.`, or the reason a slot cannot act.

## Main windows

### Target window

![Target window](images/target_window.png)

Always on screen. Shows the selected target. Gems open everything else.

| | Part | Function |
|---|---|---|
| 1 | Stance picture | Dove in peace mode. Weapon, bow or spell in combat modes. Click to switch between peace and combat |
| 2 | Community | Opens main menu window on Community |
| 3 | Spells | Opens on Spells |
| 4 | Character | Opens on Character |
| 5 | Shortcut Menu | Shows or hides Shortcut Menu. Green while shown |
| 6 | World | Opens main menu window on World |
| 7 | Settings | Opens on Settings |
| 8 | Hand ![](images/ic_hand.png) | Uses selected target |
| 9 | Magnifying glass ![](images/ic_examine.png) | Examines selected target |
| 10 | Pack | Opens or closes main pack's window. Drop an item here to send it to the main pack |

- **Section gems** (2 to 4, 6, 7): lit while a window shows that section. Press a lit gem to close that window.
- **Bow stance picture** shows ammunition count.
- **Target line:** name at the bottom. Health bar for creatures and players. Mana bar for items with mana. Stack count before the name.
- No pin or close button. Moves like any window.

### Main menu window

One window for every game panel. Sections along the top, pages under each.

**To open:** press a section gem in the target window, or a key.

| Section | Pages | Default key |
|---|---|---|
| Backpack | | B |
| Community | Allegiance, Fellowship, Friends, Squelch | L opens Fellowship |
| Spells | Spellbook, Components | J opens Spellbook |
| Character | Attributes, Skills, Titles, Information, Cantrips, Luminance | K opens Skills |
| Quests | Contracts, Journal, Books | none |
| World | Map, Atlas, House | M opens Map |
| Settings | Game Play, Character, Chat, Config, Keybinds | O opens Config |

- **Keys:** every page except Keybinds has a command on Settings, Keybinds, group `Main Menu`, named `Section: Page`. Press a key again to close its window.
- **Multiple windows:** Shift and click a tab to open it in another window. Target window gems do the same. Keep Backpack open beside Spellbook or Map.
- **Sizing:** drag bottom edge of Backpack page and Settings, Config. Drag right or bottom edge of Map page. Sizes are saved.
- Escape closes it. No pin.

### Community

**To open:** L for Fellowship, or Community gem in the target window: ![](images/ic_community.png)

![Allegiance page](images/allegiance.png)

| Page | Contents |
|---|---|
| `Allegiance` | Allegiance name, rank, followers, monarch, patron, vassals with experience produced. `Swear` (to player selected in the world), `Break`, `Kick`. All ask for confirmation. `Ignore Allegiance Requests` |
| `Fellowship` | Outside a fellowship: name field and `Create Fellowship`. Inside: fellows with level, share and health, stamina and mana bars. `Leader`, `Quit`, `Open` / `Close`, `Recruit`, `Dismiss`, `Disband`. Four check boxes for requests and sharing |
| `Friends` | Friend list, online first. `Send Tell`, `Remove`, `Add a Friend`, `Appear Offline` |
| `Squelch` | Squelched characters and accounts. Type a name, press `Squelch Character` or `Squelch Account` |

![Friends page](images/friends.png)

![Squelch page](images/squelch.png)

### Spells

**To open:** J, or Spells gem in the target window: ![](images/ic_spells.png)

![Spellbook](images/spellbook.png)

**Spellbook**

| Part | Function |
|---|---|
| `Schools`, `Levels` | Tick to narrow the list |
| `Self` / `Other` | Narrow by target. Both ticked shows both. Neither ticked shows all |
| `Harmful` / `Beneficial` | Narrow by effect. Same rule |
| `Spell Description` | Details of selected spell |

| Action | Result |
|---|---|
| Double click a spell | Adds it to first empty Shortcut Menu slot. Bottom row first, from the left. None empty: notice `No empty slots available.` |
| Drag a spell to a slot | Places it there |
| Right click a spell | `Examine`, `Add to Shortcut Menu`, `Remove from Spellbook` |

Learning a new spell opens the Spellbook on it, when its school and level are ticked in the Spellbook.

![Components](images/components.png)

**Components.** Scarabs, Prismatic Taper and Chorizite held.

1. Enter an amount under `Keep` for each component.
2. Turn on `Automatically Buy Spell Components`.
3. Open a vendor that sells a component held below its `Keep` amount.
4. Answer `Yes` to `Buy Spell Components?`. Shortfall is bought.

Saved per character.

### Character

**To open:** K for Skills, or Character gem in the target window: ![](images/ic_character.png)

![Attributes page](images/attributes.png)

Left column on every page: name, heritage, title, level, luminance, total experience, experience to next level.

| Page | Contents |
|---|---|
| `Attributes` | Attributes and vitals, base and buffed values. Select a row to raise it. `+10` arrow raises ten times, `+1` arrow once. Grey arrow: not enough experience |
| `Skills` | Groups: `Specialized Skills`, `Trained Skills`, `Untrained Skills`, `Unusable Skills`. Raised the same way. Untrained skills have one arrow to train. Asks for confirmation |
| `Titles` | All earned titles. `Set as Display Title`, or double click |
| `Information` | Read only. Birth, time played, deaths, resistances, innate attributes, masteries, burden, augmentations |
| `Cantrips` | New. See below |
| `Luminance` | New. See below |

![Cantrips](images/cantrips.png)

**`Cantrips`.** Every cantrip from worn items, by group. Shows level (`Minor` to `Legendary`) and source item. `(2)`: two items give it. `-`: not active.

![Luminance](images/luminance.png)

**`Luminance`.** Luminance spent, and each seer's auras with progress. Green: complete. Yellow: partial. Grey: none.

### Quests

**To open:** `Quests` tab of the main menu window. No target window gem and no default key. Page commands are on Settings, Keybinds.

![Contracts](images/contracts.png)

**Contracts**

- Click `Contract` or `Status` to sort.
- `Contact Location` and `Quest Area` coordinates are links. Click to set as destination. Compass points there.
- `Abandon` asks for confirmation.

![Journal page](images/journal.png)

**Journal.** Personal notes, one page each.

| Control | Function |
|---|---|
| `New`, `Delete` | Adds a page. Removes selected page, after confirmation |
| Two gems | Move page up or down |
| `Title`, `Label`, `Notes` | Page text. Saved as typed |
| `Location`, `Record` | `Record` writes current coordinates |
| `Search` | Searches titles, labels and notes |

![Books page](images/books.png)

**Books.** Carried books and notes, plus any book opened in the world. Pick book and page from the two lists. Writable books have `New Page` and `Delete Page`.

## Inventory

Four places handle items and packs:

| Place | Purpose |
|---|---|
| Backpack page | Full inventory, in the main menu window |
| Main pack's window | Compact window for one pack |
| Autopack | Sorts items into packs by rules |
| Global Inventory | Searches items across all characters |

### Backpack page

**To open:** B, or `Backpack` tab of the main menu window.

![Backpack page](images/backpack.png)

| | Part | Function |
|---|---|---|
| 1 | Character | Character as worn. Drop an item here to wear it. Click a worn piece to select it |
| 2 | Equipment | Worn items in their slots |
| 3 | `Ratings` | Damage, Damage Resist, Critical Damage, Critical Damage Resist |
| 4 | `Auto Combine`, `Recharge Equipment` | Two switches. Green while on ([details](#auto-combine-and-recharge-equipment)) |
| 5 | `Select Target` | Sets the player for the give gems ([details](#give-selected-and-give-all)) |
| 6 | Large gems | `Autopack`, `Global Inventory`, `Give Selected`, `Give All`, `Show Protected Items` |
| 7 | Burden | Burden bar and percentage. Green under 100%, yellow from 100%, red from 200% |
| 8 | Packs column | Main pack on top, side packs below. Bar shows how full each pack is |
| 9 | Pack heading | Pack name. Right click to rename |
| 10 | Slots | Items in that pack |

**Multiple packs open at once.** Biggest change from retail, where one pack shows at a time. Each open pack lists under its own heading. Move, organize and give items across packs in one view.

- **Open or close a pack:** click it in the packs column. Open packs show a blue frame.
- Main pack is open by default. Open packs are saved per character.
- Scroll to reach lower packs.
- Drag bottom edge of the window for a taller page.

### Selecting items

![A selected item with its menu](images/item_menu.png)

Items select like files on a computer. Select several, then move, give, sell or protect them together. Selected items show a **light blue frame**.

| Action | Result |
|---|---|
| Click | Selects one item |
| Ctrl and click | Adds or removes an item |
| Shift and click | Selects a range, from last clicked item to this one, across open packs |
| Ctrl, Shift and click | Adds a range to the selection |
| Right click, `Select All` | Selects every item of the same kind, in every pack |
| Click empty space, or Escape | Clears selection |

- One selection covers Backpack page and main pack's window together.
- Loot window supports multiple selection too.
- Clicked item also becomes the selected object in the target window.

### Moving and using items

| Drag item to | Result |
|---|---|
| Another slot | Moves there. Other items shift |
| Stack of the same item | Joins the stack |
| Pack in packs column, or pack picture in target window | Goes into that pack |
| Character | Worn or wielded. Mana stones are used on the character |
| Ground | Dropped. Several items ask for confirmation |
| Vendor, trade, salvage or loot window | Added there |
| Shortcut Menu slot | Creates a slot for it |

- Selected items move together.
- Ctrl and drag an unselected item: adds it and drags the whole selection.
- Double click uses or wields an item.
- Outline shows where a drag will land.

**Moving several items.** Items move one after another. Progress shows at the pointer: `Moving Items: 4 of 23`. Escape stops it. Chat reports any items that did not move.

### Marks on a slot

![Marks on item slots](images/protected_items.png)

| Mark | Meaning |
|---|---|
| Light blue frame | Selected |
| Red shield, bottom left | Protected ([details](#protected-items-and-packs)). Shown while `Show Protected Items` is on |
| Number, bottom right | Stack count |

### Item menu

Right click an item. Unselected items are selected first.

| Row | Function |
|---|---|
| `Examine` | Opens examine window. One item selected |
| `Select All` | Selects every item of the same kind, in all packs. Skips protected and worn items. Shown when more than one exists |
| `Split Stack` | Opens a box to set an amount to split off |
| `Move to Pack` | Moves selected items to the chosen pack. On a worn item: takes it off into that pack |
| `Sort Pack` | Sorts the pack holding this item, by `Item Type`, `Weight` or `Value` ([details](#sort)) |
| `Protect Items` / `Unprotect Items` | Adds or removes protection on selected items |

![Split Stack box](images/split_stack.png)

**`Split Stack` box.** Slider and number field. Starts at half the stack. Press `Split` or Enter. While open, dragging the stack carries only the chosen amount.

### Packs

![Packs column](images/packs_column.png)

Main pack on top, side packs below.

| Goal | Steps |
|---|---|
| Open or close a pack section | Click the pack |
| Put an item in a pack | Drop it on the pack |
| Reorder packs | Drag a pack up or down the column |
| Empty one pack into another | Drag pack onto a slot of the other pack. Unprotected items move, as many as fit |
| Empty a pack into a chest or corpse | Drag pack onto the loot window |
| Drop a pack | Drag it to the ground. Asks for confirmation |
| Check how full a pack is | Bar beside it, or tooltip |

- **Foci** sit in the column. They hold nothing.
- **Pack menu** (right click a pack): `Examine`, `Protect Pack` or `Unprotect Pack`.

![Rename Pack](images/rename_pack.png)

**`Rename Pack`.** Right click a pack name, on its heading or in the main pack's window. Menu opens with `Rename Pack`.

- Up to 24 characters. Enter saves.
- Empty name restores the default.
- Main pack can be renamed too.

### Main pack's window

![Main pack's window, with the main pack and with a side pack](images/main_pack_window.png)

Compact window for one pack. Eight slots wide, with a row of packs on top.

**To open:** pack picture at the right of the target window: ![](images/ic_pack.png) Press again to close.

| Goal | Steps |
|---|---|
| Show a side pack | Click it in the top row. Pack name shows at top left |
| Return to main pack | Click the same pack again |
| Change height | Drag top edge. 3 to 13 rows of slots |

- Top row holds 8 side packs.
- Scrollbar replaces the eighth column when a pack has more slots than fit.
- Works like the Backpack page: selection, drag and drop, item menu with `Sort Pack`, `Rename Pack`, `Protect Pack`.
- Close button, no pin. Escape does not close it. Reopens at login if left open.

### Sort

![Sort Pack in the main pack's window](images/sort_pack_menu.png)

**To sort a pack:** right click any item in it. `Sort Pack`, then a type.

| Type | Order |
|---|---|
| `Item Type` | Melee weapons, missile weapons, casters, armor, clothing, jewelry, gems, mana stones, healing kits, food, spell components, scrolls, keys, lockpicks, money, trade notes, salvage, then everything else |
| `Weight` | Heaviest stack first |
| `Value` | Most valuable stack first |

- Sorts the pack holding the right-clicked item. Other packs are untouched.
- Works on the Backpack page and in the main pack's window.
- Stacks never merge.
- Protected items keep their slots.
- Protected packs cannot be sorted. `Sort Pack` is grey:

  ![Grey Sort Pack on a protected pack](images/sort_pack_grey.png)

- Packs never move.
- Escape stops a sort.

### Protected items and packs

Protection prevents automation features from working on the item, it can also be used for quick transfer of loot items using the Give All feature.

**Protected items are skipped by:**

- `Give All`
- `Select All`
- `Sort`
- `Autopack`
- `Auto Combine` and `Recharge Equipment`
- Dropping a whole pack on a vendor, trade, salvage, house, loot or chest window, or on another pack

**Protected items can still be** used, sold, given or dropped by hand.

A protected pack still receives items from `Autopack`.

Decal plugins do not see protection. A plugin that salvages or moves items can act on protected items.

| Goal | Steps |
|---|---|
| Protect items | Select items. Right click, `Protect Items` |
| Remove protection | Right click, `Unprotect Items` |
| Protect a pack | Right click pack in packs column, `Protect Pack`. Protects everything inside |
| Remove pack protection | Right click pack, `Unprotect Pack` |
| Show protection marks | `Show Protected Items`: ![](images/ic_show_prot.png) On by default. Protected items and packs show a red shield |

- Worn items always count as protected.
- Saved per character on this computer.

### Give Selected and Give All

![Large gems](images/large_gems.png)

| | Gem | Function |
|---|---|---|
| 1 | `Autopack`  ![](images/ic_autopack.png) | Opens Autopack window |
| 2 | `Global Inventory`  ![](images/ic_global.png) | Opens Global Inventory window |
| 3 | `Give Selected`  ![](images/ic_give_sel.png) | Gives selected items to target player. Includes protected items. No confirmation |
| 4 | `Give All`  ![](images/ic_give_all.png) | Gives all unprotected items in packs to target player. Asks for confirmation |
| 5 | `Show Protected Items`  ![](images/ic_show_prot.png) | Shows red shield on protected items. Green while on |

**Giving items to another player:**

1. Select player in the world.
2. Press `Select Target` gem under `Ratings`: ![](images/ic_select_target.png) Player name appears in the field.
3. Press `Give Selected` or `Give All`.

- Give gems stay grey until a target player is set, and while items are being moved.
- Worn items and packs are never given.
- Target resets each session.

### Auto Combine and Recharge Equipment

![Two switches on the Ratings line](images/ratings_gems.png)

Two switches on the `Ratings` line. Green while on. Off by default. Saved per character.

| Switch | Function |
|---|---|
| `Auto Combine` ![](images/ic_auto_combine.png) | Joins partial stacks of the same item. Combines two partial bags of salvage with matching material and workmanship. Needs a Ust in the packs for salvage |
| `Recharge Equipment` ![](images/ic_recharge.png) | Watches mana of worn items. Under 20%, and not attacking: uses the charged mana stone with the least mana |

- Full stacks are left alone.
- No charged stone: notice `No Charged Mana Stone Available in Inventory`.
- Both wait during a drag, an item use, any series of moves (sort, give, `Autopack`, purchases), while a vendor, trade or salvage window or the `Split Stack` box is open, and while a recovery slot acts.
- Neither touches protected items.

### Autopack

![Autopack window](images/autopack.png)

Moves items into packs by rules.

**To open:** `Autopack` gem on the Backpack page: ![Autopack gem](images/gem_autopack.png)

**Rules**

- Each rule has a name, a target pack and up to 8 conditions.
- Target pack: `Main Pack`, or `Pack 1` to `Pack 8`, counted down the packs column. Foci are not counted.
- An item must meet every condition of a rule.
- Rules are checked top to bottom. First match wins.
- Check box turns a rule on or off.
- `Matches` column shows each rule's conditions.
- Up to 256 rules. One list per character.

**Conditions**

| Field | Test |
|---|---|
| `Name`, `Inscription` | `matches` text. Case sensitive. `\|` separates choices. `^` and `$` mark start and end |
| `Object Class` | `is` a kind of item |
| `Coverage`, `Equip Slot` | `is` or `includes` the ticked body parts or slots |
| `Material` | `is` a material |
| `Value` | `at least` or `at most` an amount |

**Buttons**

| Button | Function |
|---|---|
| `New Rule`, `Delete Rule` | Adds an empty rule. Removes selected rule |
| `Add Selected Item` | Creates a rule from the item selected in the Backpack: exact name, kind, coverage, slot, material, current pack |
| `Move Up`, `Move Down` | Changes rule order |
| `Import` | Adds keep rules from a `.utl` loot profile (VTank, Mag-Tools or Utility Belt). Chat reports rules added and skipped |
| `Add Condition`, `Remove` | Adds or removes a condition |
| `Clear All` | Removes every rule. Asks for confirmation |
| `Autopack` | Runs the rules now. No confirmation |

**A run**

- Moves each matching item to its rule's pack. Progress shows at the pointer. Escape stops it.
- Skips items with no matching rule, and items already in the right pack.
- Never moves worn items, packs or protected items.
- Full or missing pack: item stays.

Key command: `Autopack`. No default key.

### Global Inventory

![Global Inventory window](images/global_inventory.png)

Searches items across all characters, with full item details.

**To open:** `Global Inventory` gem on the Backpack page: ![Global Inventory gem](images/gem_global_inventory.png)

Items are saved on this computer as each character plays. List covers characters on the current server.

**Finding items**

| Control | Function |
|---|---|
| `Filter` | Type words. Every word must match. Searches name, type, effect, info, details and character |
| `"quoted words"` | Matches as a phrase |
| `word*2` | Matches items with that word at least twice |
| Categories | `Weapons`, `Armor`, `Clothing`, `Jewelry`, `Cloaks`, `Summons`, `Aetheria`, `Salvage`, `Others`. One at a time. Each has finer check boxes |
| `Doubles` | Items with a doubled cantrip |
| `Worn` | Adds worn items to the list |
| Column heading | Click to sort. Click again to reverse |
| `Reset` | Clears filter, boxes and sort |
| `Export JSON` | Writes the list to a file. Chat names the file |

Count shows at the right of the filter row: `1,284 items on 4 characters`, or `7 of 1,284 items` when filtered.

**Rows**

| Action | Result |
|---|---|
| Hover a row | Shows the item's hover card. Works for any character's item |
| Click a row | Puts item description in chat. Selects the item in the Backpack if the current character carries it |

- `Character` column: `+Name`, `+Name (worn)` or `+Name (<storage>)`.
- Grey row: no details saved yet.

![Characters tab](images/global_inventory_characters.png)

**`Characters` tab.** Every saved character on this server, with item count and last update. `Remove` deletes a character's saved items, after confirmation. Current character cannot be removed.

**`Settings` tab**

| Option | Function |
|---|---|
| `Appraise Items Automatically` | Quietly examines new items to save their details. On by default |
| `Search Containers While Open` | Also saves the character's own house storage while open. On by default |
| `Import VGI Database...` | Imports a Virindi Global Inventory database. Usual file: `VirindiPlugins\VirindiGlobalInventory\_<Server>.db`. Current server only. Skips characters already saved |

Window can be sized. Key command: `Global Inventory`. No default key.

### Hover Descriptions

![Hover card on an item](images/hover_item.png)

Rest the pointer on an item or spell to see its details on a card. No examine needed.

**Works on:** every item slot (Backpack, main pack's window, Shortcut and Auxiliary Menu, loot, vendor, trade, salvage, worn items), and spells in the Spellbook and effects window.

**Card sections,** shown when the item has them:

- Main figures: armor level, damage, defense bonuses, uses
- Protections
- `Ratings`
- `Properties`: imbues, slayer
- Tags: `Attuned`, `Bonded`, `Tinkered`, set
- `Spells`, with mana bar
- `Requires`: green when met, red when not
- `Enchantments`
- `Value` and `Burden`

**Value colors:** green when raised by an enchantment. Red when lowered.

**Hold Shift** to keep the card in place. Then move the pointer onto it.

On a spell row: that spell's card opens beside it.

![Shift held on a spell's row](images/hover_shift_spell.png)

On the `Enchantments` line: a list of each active enchantment and its effect.

![Shift held on the Enchantments line](images/hover_shift_enchantments.png)

Spell card, in the Spellbook and effects window:

![Hover card on a spell](images/hover_spell.png)

- Unseen items show a short card first. Full card follows after a quiet examine.
- Shortcut Menu spell and item slots show the same card. Macro and function slots show a plain tooltip.
- **To turn off:** `Hover Descriptions` on Settings, Game Play. Item slots then show a small name tooltip.

## Shortcut Menu

![Shortcut Menu](images/shortcut_menu_head.png)

Slots for items, spells, attacks, macros and automatic functions. 12 slots per row, 1 to 4 rows, 8 pages. All rows change with the page.

**To show or hide:** Shortcut Menu gem in the target window: ![](images/ic_shortcut.png) Key command: `Toggle Shortcut Menu`. No default key.

| Control | | Function |
|---|---|---|
| Page arrows and number | | Change page. Number shows current page. Page 8 wraps to page 1. Keys: `Next Page`, `Previous Page`, mouse thumb buttons by default |
| `Clear Page` | ![](images/ic_clear_page.png) | Empties every slot on the current page, all four rows. Asks for confirmation |
| `Smaller` | ![](images/ic_smaller.png) | Shrinks the menu. 80 to 200%, separate from `Interface Scale` |
| `Larger` | ![](images/ic_larger.png) | Enlarges the menu |
| `Pin` | ![](images/ic_sm_pin.png) | Hides head and frame. Slots and page arrows stay. Hold Left Control to show the frame |
| `Close` | ![](images/ic_sm_close.png) | Hides the menu. Slot keys and automation stop while hidden |

### Slots

**Default keys.** Key shows at the top of each slot.

| Row | Keys | Slot label |
|---|---|---|
| Bottom row (`Row 1`) | 1 2 3 4 5 6 7 8 9 0 - = | `1` |
| `Row 2` | Same keys, C held | `C+1` |
| `Row 3` | Same keys, V held | `V+1` |
| `Row 4` | Same keys, Alt held | `A+1` |

- **Held keys:** hold an ordinary key like a modifier. Hold C, press 1.
- Slot labels: `C+` also means Ctrl, `S+` Shift, `A+` Alt.
- Keys work for hidden rows too.

**Filling a slot**

| Action | Result |
|---|---|
| Drag an item from the Backpack | Creates an item slot. Worn items stay worn |
| Drag a spell from the Spellbook | Creates a spell slot |
| Double click a spell in the Spellbook | Fills first empty slot |
| Drag a slot onto another | Moves it. Two filled slots swap |
| Drag a slot out of the menu | Removes it |

Item slots stand for a kind of item, not one piece. Any carried item of that kind is used. Number shows total carried.

**Using a slot:** click it, or press its key.

**Slot menu** (right click):

![Slot menu of an Auto Buff slot](images/slot_menu.png)

| Row | Function |
|---|---|
| `Examine` | Item and spell slots |
| `Edit Macro...` / `Add Macro...` | Opens macro window for the slot |
| `Set Key...` | Opens Settings, Keybinds on that slot's row |
| `Clear Slot` | Empties the slot |
| `Autocast` | `Auto Buff`, `Summon` and recovery slots. Runs the slot automatically. Check mark while on |
| `Buff While Idle` | `Auto Buff` slots with `Autocast` on ([details](#auto-buff)) |

**Slot marks**

| Mark | Meaning |
|---|---|
| Number, bottom right | Stack count, or uses left on a kit or essence. Yellow at 4 to 2, red under 2. Grey `0`: none carried |
| Greyed slot | Cannot act now. Tooltip gives the reason, such as `Requires magic stance.` |
| Grey cover with seconds | Item cooldown. Item can still be used |
| Blue shade draining down | Time left of that spell on the selected target |
| Red shade | Selected enemy is out of range for this attack |
| Green turning arrow, top left | `Autocast` on. Red on `Auto Buff` while no run can start. Red on `Summon` in peace mode |
| Soft green pulse | Macro or `Auto Buff` running from this slot. Click to stop |
| Small picture, bottom left | Red shield: protected item. Spirit: `Summon` with `Autofill Spirit`. Standing figure: `Auto Buff` with `Buff While Idle` |

**Options** (Settings, Game Play, `Shortcut Menu Options`):

| Option | Default | Function |
|---|---|---|
| `Shortcut Menu Rows` | 3 | Rows shown, 1 to 4, counted from the bottom. Hidden rows keep their slots |
| `Shortcut Menu Opacity` | 75% | Background opacity of Shortcut and Auxiliary Menus |
| `Show Auxiliary Shortcut Menu` | On | Shows the Auxiliary Menu |
| `Show Target Effect Timers` | On | Blue timer on spell slots |
| `Show Key Labels` | On | Key label at the top of each slot |
| `Hide Blank Slots` | Off | Pinned menu shows only filled slots. Blank slots return while dragging or holding Left Control |
| `Disable Dragging` | Off | Slots cannot be dragged out. Drops into slots and `Clear Slot` still work |
| `Cooldown Timers` | On | Grey cover with seconds |
| `Shortcut Range Indicator` | On | Red shade on attacks out of range |

Slots and their settings are saved per character and server.

### Macros and functions

![Right click on a slot, Add Macro...](images/slot_add_macro.png)

**To open the macro window:** right click a slot, `Add Macro...`.

A slot holds a macro or a function. Never both.

**`Macro` tab.** Chat commands, run in order.

| Field | Contents |
|---|---|
| `Macro Name` | Up to 80 characters |
| `Icon` | Pick from `All Icons` or `Your Items and Spells`. Search field finds an item, known spell or icon |
| `Commands, One per Line` | Any chat command starting with `/` or `@`. `/wait <ms>` pauses. Up to 128 commands |
| `Extra Delay Between Commands (ms)` | Pause added between commands |

- Red line shows why a macro cannot be saved.
- Running macro pulses green on its slot. Notice: `Macro: <name> · running`.
- Click the slot or press its key to stop.
- One macro runs at a time.

**`Function` tab.** Pick a function from the row under `Function Type`. Options show under `Function Options`.

| Function | Slot action |
|---|---|
| `Melee High`, `Melee Medium`, `Melee Low` | Melee attack at that height |
| `Missile High`, `Missile Medium`, `Missile Low` | Missile attack at that height |
| `Target Self` | Selects the character |
| `Wand Spell` | Casts the built-in spell of the held caster. Needs magic mode |
| `Element Changer` | Adds seven element slots to the top row ([details](#element-changer)) |
| `Auto Buff` | Buffs the character ([details](#auto-buff)) |
| `Health Recovery`, `Stamina Recovery`, `Mana Recovery` | Restores a vital ([details](#recovery)) |
| `Summon` | Uses a summoning essence ([details](#summon)) |

Shortcut Menu page is locked while the macro window is open.

### Element Changer

Seven slots that switch every war spell on the page to another element. One set of spell slots covers all seven elements.

![Element changers in the top row, fire chosen](images/element_changer_fire.png)

**Setup**

1. Place war spells on a page, any element.
2. Right click an empty slot on that page. `Add Macro...`, `Function` tab, `Element Changer`, `Save`.
3. Answer `Yes` to `Replace slots 1 to 7 of the top row on this page?`

![The question before the changers are placed](images/element_changer_question.png)

Changers fill slots 1 to 7 of the highest row shown: fire, frost, acid, lightning, pierce, bludgeon, slash.

![A changer's tooltip](images/element_changer_tooltip.png)

**Use.** Press a changer, by click or key. Every war spell on the current page, all rows, becomes the same spell in that element. Bolts stay bolts, streaks stay streaks, rings stay rings, same level.

Lightning pressed:

![Lightning chosen](images/element_changer_lightning.png)

Bludgeon pressed:

![Bludgeon chosen](images/element_changer_bludgeon.png)

- **Orange frame:** changer of the element currently in use.
- **Unknown spell** in the new element: still switched, slot greyed.
- **No counterpart** in the new element: spell stays.
- **Other slots** are untouched: items, other spells, macros, functions.
- **Each page** has its own changers. Only the current page switches.
- Changers drag like any slot. Dragged out, a changer is gone until `Element Changer` is used again.

### Missile weapons and ammunition

Bows, crossbows and atlatls equip their ammunition automatically when used from a slot.

**Setup:** place ammunition in the slot directly above the weapon, same column.

![Ammunition above its weapons](images/ammunition.png)

Middle row: bow, atlatl and crossbow, each with ammunition in the slot above. Bottom row: attack slots. `Missile High` and `Missile Medium` are lit in missile mode. Melee slots are dimmed.

**Pressing a weapon slot:**

1. Wields the weapon.
2. Searches up the same column, through shown rows. Wields the first matching ammunition: arrows for bows, quarrels for crossbows, darts for atlatls.
3. Keeps worn ammunition if it already matches.

- **Different ammunition per slot:** place the same bow in two columns with different ammunition above each.
- **Switching in combat:** press another weapon slot. Peace mode, weapon, ammunition and combat mode all change automatically. Works for bows, crossbows, thrown weapons, melee weapons and casters.
- A second weapon press during a switch is queued.
- Pressing the slot of the held weapon puts it away.
- **No matching ammunition** above the slot or worn: character stays in peace mode. Notice: `You are out of ammunition!`

### Auto Buff

![Auto Buff running](images/auto_buff_running.png)

One slot that buffs the character. No spell list needed.

**Spells cast,** self spells only, from known spells:

- Mastery of every trained and specialized skill
- Six attributes
- Regeneration, Rejuvenation, Mana Renewal
- Armor and seven protections
- Impenetrability and seven banes
- Auras for the held weapon or caster

Highest reliable level is used: school skill at least 30 above spell difficulty. Magic skills first, auras last.

**Options**

![Auto Buff options](images/macro_auto_buff.png)

| Option | Function |
|---|---|
| `Casting Items` | Casters to buff with. Top row is the default (`Set as Default`). With no caster held, the first carried one is wielded for the run, then the previous item is restored |
| `Additional Spells and Items` | Extras for the end of a run. `Add Selected Spell`: spell selected in the Spellbook. `Add Selected Item`: item that casts on use, such as a gem |

**Running**

| Method | Behavior |
|---|---|
| Press | Casts the full series. Progress: `Buffing: 30 of 48`. Click the slot or press Escape to stop |
| `Autocast` | Keeps buffs up. Starts when a buff is missing or under 5 minutes. Then renews every buff under 10 minutes |
| `Buff While Idle` | Needs `Autocast`. While idle: starts at 20 minutes, renews everything under 25 |

- **In combat:** `Autocast` waits. Combat means any attack or cast by or at the character in the last 10 seconds.
- **From melee or missile mode,** out of combat: switches to peace mode, wields the caster, casts, then restores weapon and mode.
- **Fizzles** are recast, up to three more times.
- **Missing components or mana:** no check before casting. A spell the server refuses is passed over.
- After an `Autocast` run, the same buffs are not checked again for 60 seconds.
- **Existing buffs** at the same or higher level count, whoever cast them.
- **No caster:** notice `No Casting Item Available`.
- Recovery slots with `Autocast` on check health, stamina and mana before each spell and act first.

### Recovery

![Recovery options](images/macro_recovery.png)

Three functions, one per vital.

- `Autocast` on: acts when the vital drops below its threshold.
- Press: one action. Nothing when the vital is full.

| Option | Function | Default |
|---|---|---|
| `Combat Threshold`, `Non-Combat Threshold` | Level the vital must drop below, in and out of combat. 5 to 95% | Health 45 / 45. Stamina 45 / 45. Mana 30 / 45 |
| `Emergency Below` | `Health Recovery` only. Below this level the `Emergency` list is used. 0 turns it off | 15% |
| `Recovery Priority` | Methods, tried top to bottom. `Move Up`, `Move Down`, `Turn On or Off`. `Health Recovery` has two lists: `Normal` and `Emergency` | |
| `Recovery Items` | Kits, food, potions and casters to use. Select an item in the Backpack, press `Add Selected Item`. One kit, food or potion covers every carried item of its kind | |

**Methods**

| Vital | Methods |
|---|---|
| Health | `Healing Kit`, `Stamina to Health`, `Mana to Health`, `Heal Self`, `Food or Potion` |
| Stamina | `Stamina Kit`, `Revitalize Self`, `Food or Potion` |
| Mana | `Mana Kit`, `Stamina to Mana`, `Food or Potion` |

- Spells use the highest known level. Casters are wielded and restored as with `Auto Buff`.
- `Stamina to Health` and `Stamina to Mana` need 20% stamina. `Mana to Health` needs 20% mana.
- Protected items are used.
- Nothing available: notice every 30 seconds. `Warning: could not find a way to regain vital 'Health'`

### Summon

![Summon options](images/macro_summon.png)

Slot for summoning essences.

| Part | Function |
|---|---|
| `Essences` | Essences to use. Top row is the default (`Set as Default`). When it runs out, the next carried essence takes over |
| Press | Uses the default essence. Slot shows uses left and cooldown |
| `Autocast` | Summons whenever the cooldown ends. Needs a combat mode, a selected enemy and a started fight. Waits as long as the pet lives. No pet timer |
| `Autofill Spirit` | Refills the essence with an Encapsulated Spirit, in peace mode, when uses drop below `Autofill Spirit Below` (1 to 49, default 10). None carried: `No Encapsulated Spirit Available in Inventory` |

**One `Autocast` per kind.** Across all pages: one `Auto Buff`, one `Summon`, one of each recovery function. Row is grey on other slots.

### Auxiliary Menu

![Auxiliary Menu](images/auxiliary_menu.png)

Server shortcut slots 1 to 16. Items only. Two rows of 8. Saved by the server. Does not change with the page.

| | |
|---|---|
| Keys | F1 to F8 for the top row. Same keys with C held for the bottom row |
| Slot menu | `Examine`, `Set Key...`, `Clear Slot` |
| Show or hide | `Show Auxiliary Shortcut Menu` on Settings, Game Play |
| Size | Follows `Interface Scale` |
| Move | Hold Left Control, drag |

## Combat

### Combat bar

![Combat bar](images/combat_bar.png)

Retail combat bar, new look. Shows automatically in melee and missile mode. Requires character option `Advanced Combat Interface` off.

| Part | Function |
|---|---|
| Slider | `Speed` at the left. `Power` (melee) or `Accuracy` (missile) at the right. Click or drag to set |
| `High`, `Medium`, `Low` | Press and hold to charge an attack at that height. Release to attack. Gold arrows mark the current height |
| Three switches | `Auto Repeat`, `Auto Target`, `View Combat`. Same as the character options |

- Drag to change width, with Left Control held.
- Attacks can also be Shortcut Menu slots, `Melee High` to `Missile Low`, each with its own key. Attack slots light only in their own combat mode.
- **Jump meter:** bar that fills while jump is held. `Height` at its end.

  ![Jump meter](images/jump_meter.png)

### Scrolling Combat Text and health bars

![Combat text and a health bar](images/combat_text.png)

Both on by default. Settings, Game Play.

**`Scrolling Combat Text`.** Damage dealt rises above the monster and fades.

| Display | Meaning |
|---|---|
| Gold number | Damage from melee, missile, spell or damage over time |
| Larger number, gold to red | Critical hit |
| `EVADE` | Monster evaded the attack |
| `RESIST` | Monster resisted the spell |
| Red number above the character | Damage taken |

Servers that report each monster's health: every monster hit gets a number, ring spells included. Other servers: selected monster only.

**`Health Bars Above Mobs`.** Small health bar above each monster in the fight.

- Appears on the first attack sent at a monster.
- Disappears on death, or 15 seconds after the last attack or health change.
- Up to 16 bars, nearest first, within 50 m.

Numbers and bars keep one size at every `Interface Scale`.

### Out-of-range shading

Attack slots turn red when the selected monster is out of reach.

- Needs a monster selected, in a combat mode.
- Spells, wand spells and missile attacks use the server's own range limits.
- Missile slots also account for attack height.
- Melee slots shade only with character option `Use Charge Attack` on.
- **To turn off:** `Shortcut Range Indicator`.

### Vitals

Health, stamina and mana. Bars can sit in a row, stack, or stand upright. Length and thickness are adjustable.

One row, as in the default layouts:

![Vitals in one row](images/vitals.png)

Stacked:

![Vitals stacked](images/vitals_stacked.png)

Vertical:

![Vitals vertical](images/vitals_vertical.png)

**To change form:** hold Left Control. Frame appears with two buttons in its corner.

| Button | | Function |
|---|---|---|
| `Change Orientation` | ![](images/ic_vitals_orient.png) | Switches between horizontal and vertical |
| `Split` / `Stack` | ![](images/ic_vitals_split.png) | `Stack`: three full-length bars together. `Split`: bars end to end |

| Form | Layout |
|---|---|
| Horizontal, stacked | One under another. Health on top |
| Horizontal, split | One row: Health, Stamina, Mana |
| Vertical, stacked | Side by side. Health at the left |
| Vertical, split | One column. Mana on top, Health at the bottom |

| Goal | Steps |
|---|---|
| Show or hide numbers | Click the vitals |
| Move | Hold Left Control, drag |
| Change length | Hold Left Control, drag a short edge |
| Change thickness | Hold Left Control, drag a long edge. Seven steps |

- Horizontal bars show values: `690/690`.
- Vertical bars show percentages: `100%`.
- Form, place and size are saved per character.

## Chat

### Chat windows

![Main chat window](images/chat_main.png)

**Main chat window.** Press Enter to type. Press Enter or `Send` to send.

| Part | | Function |
|---|---|---|
| Destination box | | Left of the input. Shows where text goes: `Chat` for Chat to All. Short names for others: `Fell`, `Alg`, `Gen`, `Trade`, `LFG`, `Tell` |
| Minimize | ![](images/ic_chat_min.png) | Hides every chat window behind one small button |
| Expand | ![](images/ic_chat_expand.png) | Grows the window by half the screen height. Press again to restore |
| Gold down arrow | | Appears at bottom right when new lines arrive while scrolled up. Click to jump to newest |

**Choosing a destination:** left click the destination box. Tick a destination.

![Left click on Chat](images/chat_menu_destinations.png)

**Opening chat windows 1 to 4:** right click the destination box. Tick a window.

![Right click on Chat](images/chat_menu_windows.png)

`Hide Chat Window Inputs` removes the input rows of windows 1 to 4. On by default.

![Chat Window 2 above the main chat window](images/chat_window_2.png)

Each chat window shows the kinds of lines set for it on Settings, Chat.

| Goal | Steps |
|---|---|
| Move a chat window | Hold Left Control, drag inside it |
| Size a chat window | Hold Left Control, drag near an edge |
| Select text | Drag across lines with the mouse |
| Copy text | Right click a line: `Copy Message`, `Copy Chat Window`, `Copy Selection` |
| Send a tell | Click a sender's name |
| Set a destination | Click coordinates in chat. Coordinates are blue, underlined links |
| Restore minimized chat | Click the small button, or press Enter. Button sign turns green on new text |
| Recall sent lines | Up and Down in the input |
| Reply to last tell | `/r`, then space |
| Leave the input | Escape. Text is kept |

![Right click on a chat line](images/chat_menu_line.png)

- Without Left Control, clicks go to the text.
- **Opacity:** `Inactive Opacity` and `Active Opacity` on Settings, Chat. Active while the pointer is over the chat or the input is in use. Text stays solid.
- **Text size:** `Chat Font` and `Chat Font Size` on Settings, Game Play. Not affected by `Interface Scale`.

### Chat filters

![Chat filters](images/chat_filters.png)

Settings, Chat. Rows are channels and kinds of lines. Columns are chat windows. Ticked box: that kind of line shows in that window.

15 channels, then 32 filters under seven headings:

| Heading | Filters |
|---|---|
| `Attacks on You` | Spell damage, melee and missile damage, evades, resists, periodic damage |
| `Attacks on Your Target` | Damage, resisted spells, evaded attacks, death messages |
| `Misc` | All casts, burned components, aetheria surges, cloaks, dirty fighting, expired spells, spell words, salvage |
| `You Cast` | Casts, fizzles, self buffs, heals, damage spells |
| `Others Cast` | Drain spells on the character, regeneration spells |
| `Recharge` | Healing kits, periodic healing, food and potions |
| `Messages` | NPC tells, vendor tells |

- **Default:** combat and magic lines go to the main window and Chat Window 4. Tells, allegiance and fellowship chat go to Chat Window 1.
- `Defaults` at the bottom of the page restores channels, filters, chat opacity and chat font. Asks for confirmation.

## Map, Compass and Find Target

One **destination** is shared by the Map, the Atlas and the Compass. Set it once. The Compass points to it.

**Ways to set a destination:** Map page, Atlas, `Enter Coordinates`, coordinate links in chat and on the Contracts page, House page, wiki window, Find Target. Destination stays after arrival, until cleared.

![Map page](images/map.png)

### Map page

Character, towns, portals and points of interest. Zooms from 100 m across to the whole world. Shows dungeon layouts indoors.

**To open:** M, or World gem in the target window: ![](images/ic_world.png) then `Map` tab.

Gems on the `Dereth` line:

![Gems on the Dereth line](images/map_gems.png)

| | Gem | Function |
|---|---|---|
| 1 | `Compass` | Shows or hides the Compass. Lit while shown |
| 2 | `ACCPP Wiki` | Opens the wiki window. Shown only with `Self Hosted Wiki Page` on |
| 3 | `Zoom In` | |
| 4 | `Zoom Out` | |
| 5 | `Center on Character` | Centers and follows the character. Lit while following. Dragging the map stops it |

Right column:

| Part | Function |
|---|---|
| `Position` | Character coordinates, game date and time |
| `Destination` | Destination coordinates and distance. Gem clears it |
| `Show` | Map layers: `Towns`, `Portals`, `Points of Interest`, `Labels`, `Active Route`, `Dungeon Layout`, `Fill Walkable Areas`. `Filter Map by Name` |
| `Waypoints` | Places in view, nearest first. Click to set as destination |

| Goal | Steps |
|---|---|
| Set a destination | Click a mark, an empty spot, or a `Waypoints` row |
| Move the map | Drag it |
| Zoom | Mouse wheel |
| Size the window | Drag right or bottom edge |

**Marks**

| Mark | Meaning |
|---|---|
| Gold arrow | Character |
| Green ring | Destination |
| Gold diamond | Town or point of interest |
| Purple mark | Portal |
| Dot with a number | Several places close together. Click to list them under `Waypoints` |
| Gold house | Character's own house |

### Atlas page

**To open:** World gem in the target window, then `Atlas` tab.

![Atlas page](images/atlas.png)

List of 5,066 places, with type and coordinates.

| Goal | Steps |
|---|---|
| Find a place | Type in `Search by Name`, or pick a type |
| Set a destination | Click a row. Map centers on it |
| Add places | `Import Atlas...`. Reads GoArrow and Crossroads of Dereth files |

### Compass

![Compass with a destination](images/compass.png)

Replaces the retail radar. Round map around the character. Shows every creature, player and object the radar would, in retail shapes and colors.

**To show or hide:** N, or Compass gem on the Map page: ![Compass gem](images/gem_compass.png)

| | Part | | Function |
|---|---|---|---|
| 1 | `Lock Interface` | ![](images/ic_lock.png) | Locks windows in place. Locked windows move only with Left Control held |
| 2 | `Remote Arrow` | ![](images/ic_remote.png) | Moves the destination arrow off the Compass. Draws it large on screen, with distance |
| 3 | `Find Target` | ![](images/gem_find_target.png) | Opens or closes the Find Target window. Lit while open |
| 4 | `Enter Coordinates` | ![](images/ic_coords.png) | Type coordinates, press Enter to set the destination. Click the gem while the box is open to clear the destination |
| 5 | Gold arrow | ![](images/ic_dest_arrow.png) | Points to the destination |
| | Top plate | | Character coordinates, or `Dungeon` indoors. Click to copy. Turns green on arrival |
| | Lower plate | | Destination coordinates. Distance below |
| | Map | | Click a mark to select it. Right click to also examine it. Hover for its name. Wheel zooms 100 m to 1,000 m |

- **Move:** drag the Compass. **Size:** drag the ring.
- **Large remote arrow:** hold Left Control to drag it. Stays when the Compass is hidden.
- **Indoors:** shows the dungeon outline.
- **Terrain:** impassable ground is shaded red. Contour lines show height. Options: `Compass Impassable Terrain`, `Compass Contour Lines`, `Map Impassable Terrain`, `Map Contour Lines`.
- **`Rotate Compass with Character`:** map turns with the character. Off by default: north stays up.

### Find Target

Lists everything around the character. Watches for names and alerts when one comes into range.

**To open:** Ctrl+F, or `Find Target` gem on the Compass ring: ![Find Target gem](images/gem_find_target.png)

| Tab | Purpose |
|---|---|
| `Nearby` | Everything in range, right now |
| `Detected` | Watched names that have been found |
| `Watch List` | Names to watch for |
| `Options` | Range, marks and alerts |

**Clicking a row** in `Nearby` or `Detected` selects that target and sets its position as the destination. Compass arrow points there. Destination does not follow a moving target.

#### Nearby

![Find Target, Nearby tab](images/find_target_nearby.png)

Every named object within `Detection Range`, grouped with a count.

- **Groups:** `Players`, `Portals`, `NPCs`, `Vendors`, `Corpses`, `Lifestones`, `Signs`, then everything else by name.
- Click a triangle to open or close a group. Click a group to select its nearest member.
- Fellowship members each get a row: `Fellow: <name>`.

| Control | Function |
|---|---|
| Sort list | `Sort by Default`, `Sort by Distance`, `Sort by Name`, `Sort by Relevance` |
| `Players`, `Monsters`, `Other` | Show or hide each kind. Only `Other` is ticked by default |
| `Expand All` | Opens every group |
| `Filter by Name` | Narrows the list |

#### Watch List

![Find Target, Watch List tab](images/find_target_watch_list.png)

Names to watch for. Example: `dragon` watches for anything with "dragon" in its name.

| Goal | Steps |
|---|---|
| Add a name | Type it in `Name`. Press `Add Name` or Enter |
| Match whole name only | Tick `Exact Name` before adding. Row reads `Exact`. Otherwise `Contains` |
| Add selected target's name | `Add Selected Target` |
| Pause a name | Untick its row |
| Remove a name | Select its row. Press `Remove` |

Up to 128 names. Saved per character. Not case sensitive.

#### Detected

![Find Target, Detected tab](images/find_target_detected.png)

Every target in range matching a watched name. Nearest first, with distance. `Filter by Name` narrows the list.

**When a new target is found:**

- Green chat line names it, with distance. Targets found together share one line, nearest three named:

  ![Chat alert](images/find_target_alert.png)

- Sound plays, with `Sound Alert` on.
- A target counts as new when it was not detected for 30 seconds, or when its name or class changes.
- Nearest 16 detected targets show as a red x on the Compass. Held at the edge when outside the view:

  ![Detected targets on the Compass](images/find_target_compass.png)

- With `Mark Targets in the World` on: green diamond floats over each one.

Watch runs with the window closed and the Compass hidden. Dead targets are not detected. A target counts as new again after 30 seconds out of range.

#### Options

![Find Target, Options tab](images/find_target_options.png)

| Option | Default | Function |
|---|---|---|
| `Watch for Targets` | On | Turns the watch on or off |
| `Mark Targets in the World` | Off | Green diamond over each detected target |
| `Detection Range` | 240 m | 5 to 240 m. Applies to the watch and to `Nearby` |
| `Chat Alert` | On, `Main Chat` | Green chat line, in the chosen chat window |
| `Sound Alert` | Off | Sound on a new target. `Choose Sound...`: WAV file, up to 10 seconds. `Use Default`: built-in chime. `Test`: plays it |
| `Alert Volume` | 70% | Sound volume |

### Wiki window

![Wiki window](images/wiki.png)

Shows a self-hosted copy of the AC Community Wiki inside the client. Wiki is not included. It must be running on the local network.

**Setup:** Settings, Game Play. Turn on `Self Hosted Wiki Page`. Enter the wiki address in the field below, such as `http://10.0.0.2:8080/wiki/Home`. Address must be on the local network.

**To open:** wiki gem on the Map page `Dereth` line: ![Wiki gem](images/gem_wiki.png) Gem shows only while the option is on. Lit while the window is open. Key command: `Wiki Window`. No default key.

| Control | | Function |
|---|---|---|
| `Back` | ![](images/ic_wiki_back.png) | Previous page |
| `Forward` | ![](images/ic_wiki_fwd.png) | Next page |
| `Reload` | ![](images/ic_wiki_reload.png) | Reloads the page |
| `Home` | ![](images/ic_wiki_home.png) | Returns to the entered address |
| Minimize | | Button beside `Close`. Shrinks the window to a small button |

| Goal | Steps |
|---|---|
| Change page size | Ctrl and wheel, or Ctrl with plus and minus. Ctrl+0 resets |
| Set a destination from a page | Right click coordinates, `Add to Waypoint` |
| Copy text | Select text, right click, `Copy` |
| Leave a text field | Escape. Second Escape closes the window |
| Size the window | Drag any edge |

- Game keys do nothing while typing in a page.
- Only the wiki's own pages open. Links to other sites do nothing.

## Vendor, trade and loot

These windows open automatically, as in retail: at a vendor, on a trade, with a Ust, on a corpse or chest.

- Drag several selected items, or a whole pack, in at once.
- Protected items in a dragged pack are skipped.
- Right click any item: `Examine`.
- Items on a sell list, in a trade or in the salvage window are marked in the Backpack. They cannot be moved until removed.

### Vendor

![Vendor window](images/vendor.png)

| Tab | Purpose |
|---|---|
| `Items` | Vendor stock. Pick a category at the left. Select an item to see its price |
| `Buying` | List of items to buy |
| `Selling` | List of items to sell |

**Buying**

1. On `Items`, click an item. Items sold in quantity open a small amount box.
2. Press `Buy` to buy now, or `Add to List` to add it to `Buying`. Double click also buys.
3. On `Buying`, press `Buy All` to buy the list. `Buy` buys the selected row, or the first row when none is selected.

**Selling**

1. Drag items from the Backpack onto the window. Items go on the `Selling` list. Nothing is sold yet.
2. On `Selling`, press `Sell` for the selected item, or `Sell All` for the list.

- `Clear Item` and `Clear List` remove items from a list.
- Double click, or drag out, removes an item from `Selling`.
- Each list shows its total: `Selling 12 items worth 4,500 Pyreals.`

### Trade

![Trade window](images/trade.png)

Other player at the left. `You` at the right. `Total Items` under each.

1. Drag items onto the window to offer them.
2. Press your `Trade` arrow to accept. Arrow turns green. Needs at least one item on either side.
3. Trade completes when both arrows are green.

- Press your arrow again to withdraw acceptance.
- `Clear All` empties both sides.
- Close button or Escape ends the trade.

### Salvage

![Salvage window](images/salvage.png)

1. Drag items in.
2. Press `Salvage`.

- Red line warns that items will be destroyed.
- Double click, or drag out, removes an item.
- Results arrive as chat lines.

### Loot

![Loot window](images/loot.png)

Top row: the container and its side packs. Click one to show it. Items show below.

| Goal | Steps |
|---|---|
| Take one item | Double click it, or drag it to the Backpack or main pack's window |
| Take several | Select them as in the Backpack. Right click, `Loot Selected` |
| Take everything shown | Right click, `Loot All` |
| Send selection to one pack | Right click, `Move to Pack` |
| Put items in | Drag an item, several items, or a whole pack onto the window |
| Widen the window | Drag its edge |

### Examine

![Examine window](images/examine_creature.png)

One window for items, spells, players and creatures.

**To open:** magnifying glass in the target window: ![](images/ic_examine.png) Ctrl+E, or `Examine` in any menu. Press the glass again to close.

- Follows the selection while open.
- Drag bottom edge to change height. Height is saved.
- **Inscription:** own items that can be inscribed show a box at the bottom. Up to 300 characters. Ctrl+Enter or a click elsewhere saves. Escape cancels.

### House, barber and chess

| Window | Details |
|---|---|
| House page | World, House. Shows house type, location, purchase price, maintenance paid and due, and when another house can be bought. Location is a link that sets the destination. `House Recall` recalls to the house |
| House window | Opens at the crystal outside a house. Tabs: `Buy`, `Maintenance`. Lists requirements and amounts added, green when enough. Drag items in, then press `Buy House` or `Pay Maintenance`. Buying a landscape house and paying maintenance on someone else's house ask for confirmation |
| Barber | Every retail control, new look. Head preview turns with its two arrows or a drag. `Apply` saves. `Cancel`, close button or Escape discards |
| Chess | Click a piece, then a square. `Resign` asks for confirmation. Closing the window does not end the game. `Chess` sign in the status bar reopens it |

![House window, Buy](images/house_buy.png)

![House window, Maintenance](images/house_maintenance.png)

**Server questions,** such as swearing allegiance, draining an item into a mana stone or `/die`, show in the interface's own question window.

## Settings

### Pages

**To open:** O for Config, or Settings gem in the target window: ![](images/ic_settings.png) Gem opens the page shown last.

![Settings, Game Play](images/settings_game_play.png)

| Page | Contents |
|---|---|
| Game Play | `Leave World`, `Quit`, `Help`, `Keybinds`, `Plugin Manager`, `Reset Graphics`. Interface options: `User Interface Options`, `Shortcut Menu Options` |
| Character | Character options, as in retail. Saved by the server, per character |
| Chat | Channels and lines per chat window. Chat opacity |
| Config | Sound, camera, graphics, rendering, input, screenshots |
| Keybinds | Every key |

- **Options apply immediately.** No `Apply` button.
- Sliders such as `Interface Scale` apply on release.
- Resolution changes ask to keep or revert.
- **`Defaults`** at the bottom of Character, Chat, Config and Keybinds resets that page. Asks for confirmation. Game Play has none.
- All pages except Character are saved per computer.

### User Interface Options

Settings, Game Play. Shortcut Menu options are listed under [Slots](#slots).

| Option | Default | Function |
|---|---|---|
| `Chat Font` | Arial | Chat font |
| `Chat Font Size` | By layout | Chat text size. `Tiny` to `Extra Large` |
| `Lua Plugin Text Scale` | 100% | Text size of Lua plugins |
| `Interface Scale` | By layout | Size of the whole interface. 80 to 120% |
| `Background Color` | `Oxblood` | Window background color: `Umber`, `Grey`, `Slate Blue`, `Oxblood`, `Moss`, `Violet Dusk` |
| `Main Window Opacity` | 100% | Background opacity of the main menu window. Text and icons stay solid |
| `Pack Window Opacity` | 75% | Background opacity of pack windows |
| `Snap Windows` | On | Windows snap to each other and to screen edges |
| `Health Bars Above Mobs` | On | [Combat](#scrolling-combat-text-and-health-bars) |
| `Scrolling Combat Text` | On | [Combat](#scrolling-combat-text-and-health-bars) |
| `Hover Descriptions` | On | [Hover Descriptions](#hover-descriptions) |
| `Rotate Compass with Character` | Off | Compass turns with the character. Off: north stays up |
| `Compass Impassable Terrain`, `Compass Contour Lines` | On | Red shading on ground too steep to walk. Height lines. On the Compass |
| `Map Impassable Terrain` | Off | Same shading on the Map page |
| `Map Contour Lines` | On | Same lines on the Map page |
| `Self Hosted Wiki Page` | On | [Wiki window](#wiki-window). Field below takes the wiki address |
| `Enable Autopack`, `Enable Global Inventory`, `Enable Find Target` | On | Off disables that feature completely. Gem turns grey, window closes, nothing runs in the background |

### Keybinds

**To open:** `Keybinds` tab of Settings, or `Keybinds` button on Settings, Game Play.

![Settings, Keybinds](images/settings_keybinds.png)

| Goal | Steps |
|---|---|
| Bind a key | Pick a group at the left. Click a key button. Press the new key |
| Cancel | Escape |
| Clear a key | Backspace |
| Restore AC++ keys | `Defaults`. Asks for confirmation |
| Save keys to a file | `Save As...` |
| Load keys from a file | `Load File...` |

- Each command takes two keys and a gamepad button.
- Modifiers, mouse buttons and the wheel count as keys.
- A key already in use asks whether to move it.
- **Held keys:** hold an ordinary key like a modifier. C and 1 gives `C+1`.
- Keys are saved per computer.
- AC++ has its own key set. Turning AC++ off restores retail keys.

### Default keys

Commands not listed have no default key.

| Group | Command | Key |
|---|---|---|
| `Main Menu` | `Backpack` | B |
| | `Community: Fellowship` | L |
| | `Spells: Spellbook` | J |
| | `Character: Skills` | K |
| | `World: Map` | M |
| | `Settings: Config` | O |
| `Movement` | `Move Forward`, `Move Backward` | W, S (also Up, Down) |
| | `Strafe Left`, `Strafe Right` | A, D |
| | `Turn Left`, `Turn Right` | Left, Right |
| | `Run / Walk Modifier` | Left Shift |
| | `Jump` | Space |
| | `Autorun` | Middle mouse button |
| `Camera` | `Zoom Camera In`, `Zoom Camera Out` | Mouse wheel (also Num -, Num +) |
| | `Rotate Camera Left`, `Right`, `Up`, `Down` | Num 4, 6, 8, 2 |
| | `Reset Camera` | Num 0 |
| | `First Person Camera` | Num . |
| | `Overhead Camera` | Num 5 |
| | `Bird's-Eye Camera` | Num Enter |
| | `Hold Alternate Camera` | Num / |
| | `Alternate Camera: Rotate` | Arrow keys, while held |
| | `Toggle Classic Rendering` | Alt+V |
| | `Show / Hide 3D World` | Alt+H |
| `Combat` | `Combat Mode` | ` |
| | `Closest Monster` | Tab |
| | `Next Monster` | ; |
| | `Last Attacker` | Home |
| | `High Attack`, `Medium Attack`, `Low Attack` | Page Down, End, Delete |
| | `Increase Power` or `Accuracy`, `Decrease` | Page Up, Insert |
| `UI` | `Use Selected Object` | R |
| | `Pick Up Selected Object` | F |
| | `Examine Selected Object` | Ctrl+E |
| | `Begin Chat` | Enter |
| | `Quick-Show Pinned Windows (Hold)` | Left Ctrl |
| | `Dismiss Window / Options` | Escape |
| | `Closest Player`, `Previous Player`, `Next Player` | /, comma, period |
| | `Closest Radar Object` | Backspace |
| | `Previous Nearby Item`, `Next Nearby Item` | [, ] |
| | `Compass` | N |
| | `Find Target` | Ctrl+F |
| | `Hide UI` | Alt+X |
| | `Plugin Manager` | Ctrl+Shift+F1 |
| | `Capture Screenshot` | Num * |
| | `Log Out` | Shift+Escape |
| `Emotes` | `Wave`, `Laugh`, `Cheer` | H, Y, U |
| `Shortcut Menu` | `Row 1, Slot 1` to `Slot 12` | 1 to 0, -, = |
| | `Row 2` | Same keys, C held |
| | `Row 3` | Same keys, V held |
| | `Row 4` | Same keys, Alt held |
| | `Next Page`, `Previous Page` | Mouse thumb buttons |
| | `Shortcut 1` to `Shortcut 8` | F1 to F8 |
| | `Shortcut 9` to `Shortcut 16` | F1 to F8, C held |

AC++ commands with no default key: `Toggle Shortcut Menu`, `Wiki Window`, `Autopack`, `Global Inventory`, `Chat Window 1` to `Chat Window 4`, and the other main menu window pages.

