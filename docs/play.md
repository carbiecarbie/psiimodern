# Playing PSIIModern

[Home](../README.md) · [Português do Brasil](play.pt-BR.md) · [Controls](#controls) · [Languages](#languages) · [Saves](#saves) · [Troubleshooting](#troubleshooting)

## First launch

Download [PSIIModern for Windows x64](https://github.com/carbiecarbie/psiimodern/releases/download/v1.0.0/PSIIModern-1.0.0-Windows-x64.zip). In File Explorer, right-click the ZIP and choose **Extract All**. Keep the whole folder together. Open `psiimodern.exe`.

![First launch showing Select ROM](images/setup-en.png)

If the launcher opens in Portuguese, press **L** to switch to English. Press **Enter** on **Select ROM** and choose your own copy of the US/Europe cartridge. The launcher remembers the file and verifies it again each time you play. You can also drag the ROM onto the executable in File Explorer.

Choose **Play**. At the title screen press **Enter** to start. The game now uses the original Mega Drive controls. On a keyboard, **D** confirms and **S** backs out of most menus. Press **D** while walking to open the field menu.

## Controls

In the launcher and its settings, move with the arrow keys, D-pad or left stick. Confirm with **Enter** or controller **A** and go back with **Esc** or **B**. Controller labels below follow the Xbox layout.

| In the game | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| Mega Drive A | A | X |
| Mega Drive B | S | A |
| Mega Drive C | D | B |
| Start / pause in town | Enter | Start |
| Open options | F1 | Back |
| Cycle speed | Tab | RB / R1 |
| Dungeon map, when enabled | M | LB / L1 |
| Toggle fullscreen | Alt + Enter | — |
| Reset the console | F12 | — |
| Quit during play | Esc | — |

Save before you reset or quit. Closing the game doesn't save your progress.

**To change a binding**, open **Options → Controls**. Use left or right to pick a keyboard or controller. Open **Movement** for the four directions. Select an action, confirm, release the button and press the new one. If it’s already assigned, you can swap the two actions. Choose **Apply changes** to keep your choices.

Press **Esc** or wait ten seconds to cancel an assignment. You can reassign digital buttons, including stick clicks. The left stick always moves the party. Stick axes and analog triggers can’t be reassigned. After reconnecting a controller, release the buttons and center the stick.

## In-game windows in the development build

The following controls are available in the development build after 1.0.0.
The game starts with **Original** windows on a fresh profile.

| During play | Keyboard | Controller |
| --- | --- | --- |
| Switch between Original and Enhanced | V | Y |
| Inspect bags in Enhanced | I | R3 (click the right stick) |

Switch even while reading a message or choosing a target. The bright row is the current choice. Blue rows show earlier choices. To set your preference before playing, open **Options → Windows and 3D → Game windows**.

Open the bags while walking or choosing from a field menu. The game waits while you look. Use the directions to change pages if needed. Press **I** or **R3** again to resume, or **V** or **Y** to return in Original. Remap either shortcut under **Options → Controls**. In the launcher, **Y** still changes the app language.

## Battles in 3D in the development build

This option is also newer than 1.0.0. Every battle can be seen in 3D, built live from the pictures in your cartridge. The figures gain thickness, light and reflections, the grid runs to the edges of the window and a camera follows the action. The battle itself is the original one. Orders, damage, luck, pace and sound are the same in both views.

| During play | Keyboard | Controller |
| --- | --- | --- |
| Switch what is on the screen to 3D and back | B | L3 (click the left stick) |

Press it in the middle of a fight and one picture turns into the other. The first time in a session, play stops for a moment while the 3D view gets ready. The camera rests while you choose and moves during attacks. At 2× and 4× it moves less. Both kinds of [game windows](#in-game-windows-in-the-development-build) work with it.

To set your preference before playing, open **Options → Windows and 3D → Battle view**. New profiles start with **Original**, and F5 leaves the choice alone. You can remap the shortcut under **Options → Controls**. If you already use B or the left stick's button for something else, your choice stays and the new shortcut gets a free key.

- **3D quality.** **High** is the default. **Light** drops the reflections, the glow and the smooth edges for less capable graphics cards.
- **Reduce flashes** also removes the red flash and the camera shake from the 3D view.
- **Requirements.** 3D needs a graphics card and driver with OpenGL 3.3. If yours has none, the player says so and keeps the original battles, which have no such need. The view was tested on one NVIDIA card. No modest computer has been tested yet.

[How a flat battle becomes a 3D one](how-it-works/battles-in-3d.md)

## Exploration in 3D in the development build

Towns, dungeons, caves and the open world can be seen in 3D too. Buildings, trees, walls, machines and overhead pipes gain height, light and shadow, and lean a little as the view moves. The ground and the party stay where they always were, so walking feels the same. Shops, conversations with portraits and story scenes keep the original picture.

Press the same shortcut while you walk. In a fight it changes the battle, and anywhere else it changes exploration. Each keeps its own choice under **Options → Windows and 3D**, as **Battle view** and **Exploration view**. **3D quality** and the graphics card requirements apply to both.

[How a flat map gains height](how-it-works/exploration-in-3d.md)

## Languages

The launcher follows your Windows display language for Brazilian Portuguese and otherwise starts in English. **L** or controller **Y** switches the launcher language. The game itself starts in English.

After selecting the US/Europe ROM, open **Options → Text**. Use left or right to choose a text edition, then press **Enter**.

| Edition | What to open |
| --- | --- |
| English · Original | No additional file |
| PT-BR · From Japanese | `translations/PSIIModern-pt-BR-2.psiitext` in the extracted folder |
| Brazilian Portuguese · TecToy | Your own unmodified Brazilian TecToy ROM |

[See how to select the translation](https://github.com/carbiecarbie/psiimodern/releases/download/v1.0.0/PSIIModern-Portuguese.mp4) (20-second MP4 with English subtitles).

![Text selection with the new Brazilian translation highlighted](images/text-en.png)

The new edition was translated from Japanese and runs without a Japanese cartridge. The prologue turns pages automatically. Press the Mega Drive **C** button to reveal a page, then again to advance. From the dream onward, dialogue waits for you. Short names fit the smaller windows. Longer character profiles turn their own pages.

You can change editions while walking freely. The next conversation or menu uses your choice. The same story events, title, credits and saves apply to all editions.

## Changing the pace

Open **Options** before playing or press **F1** when you can move freely. Left and right change a setting. **Enter** applies the page. **Esc** discards unconfirmed changes and goes back.

| Shortcut | Effect |
| --- | --- |
| Tab | Cycle through 1×, 2× and 4× speed |
| F2 | Cycle random encounters through normal, 50%, 200%, off and 25% |
| F3 | Set experience per survivor to 1×, 2× or 4× |
| F4 | Set mesetas to 1×, 2× or 4× |
| F5 | Restore the original speed, encounters and rewards |

The shortcuts take effect outside the app menus. Faster play also speeds up dialogue and battles. The music and effects keep their usual tempo. A held direction still moves through game lists at the regular pace.

Story battles still happen even if you turn random encounters off. The game decides both rewards when the victory wait begins. F5 keeps what you’ve earned and leaves display and map settings alone.

Under **Picture and sound**, you can switch to fullscreen and turn on **Reduce flashes**. Fullscreen is a window without borders, so you can move to another program right away. **Reduce flashes** softens damage flashes in battle and on dangerous floors. Other flashing effects remain. In [3D battles](#battles-in-3d-in-the-development-build) it also stops the camera from shaking.

The development build has three more settings on that page. 1.0.0 doesn’t have them.

| Setting | Choices |
| --- | --- |
| Picture size | **Exact** makes every game pixel the same size, so you may see borders. **Fit** uses the full height or width of the window. **TV 4:3** does the same with the slightly narrower shape of an old television. None of them cuts the picture. |
| CRT effect | **Monitor** looks like a sharp tube monitor, with visible lines and bright, clean colors. **TV** is softer, with blended colors and phosphor dots. The screen stays flat. It works with both views and needs a graphics card with OpenGL 3.3. |
| Volume | From 0 to 100% in steps of 10. It only changes the game, not Windows. |

The CRT effect covers the game’s picture. Enhanced windows, the map and the app’s menus stay sharp. The lines need room, so use a large window or fullscreen to see them well.

[Compare the three speeds in one battle](https://github.com/carbiecarbie/psiimodern/releases/download/v1.0.0/PSIIModern-Speed.mp4) (16-second MP4).

![Speed, encounters and dungeon settings](images/gameplay-en.png)

## Finding your way around

Before entering a dungeon, turn on **Options → Gameplay → Dungeon map** so the map knows where you came in. It starts off. Version 1.0.0 also had a **Transparency** option here. The development build leaves it out, and the pipes stay solid.

The map fills in as you walk. Light lines show solid edges. An open edge may lead into unexplored space. The dotted trail records where you’ve been. Return arrows show a route through known ground, favoring fewer dangerous steps over a shorter walk. A one-way drop may leave you without a known way back.

| With the map open | Keyboard | Controller |
| --- | --- | --- |
| Move the cursor | Arrow keys | D-pad or left stick |
| Change discovered floor | Q / E | LB / RB |
| Zoom | − / + | Y |
| Mark or unmark a visited square | Enter | A |
| Show or hide your trail | H | X |
| Center and toggle the route back | R | Start |
| Close | Esc | B |

The map pauses play. Point at a known passage to see its destination. Chests show whether they’ve been opened. You still walk the route yourself.

## Saves

Use a save desk in the game. Both supported ROMs and all three text editions share the **same four slots**. Saving over a slot replaces that adventure for all of them.

To move your saves, close the game. Press **Win + R**, paste `%APPDATA%\PSIIModern\shared` and press **Enter**. Back up the entire folder before replacing anything.

- `psii.sav` holds all four slots. `psii.sav.bak` is the previous complete copy.
- `maps.dat` and `maps.bak` keep map discoveries and marks with the right slots. Loading a save discards unsaved exploration. A save without matching map data still works with an empty map.
- `launcher.txt` stores preferences and local file paths. Select the files again if you move them.

Only one running copy can write to the profile. If the game reports an incomplete write on exit, keep the last complete save and its backup.

## Troubleshooting

**Which ROM works?** Use the first US/Europe release or Rev A, unmodified and uncompressed, without a copier header. Both are 786,432 bytes. The file picker shows `.bin`, `.md` and `.gen`. Changing the extension won’t change what’s inside. A Brazilian or Japanese ROM can’t start the game.

<details>
<summary>Check a ROM with PowerShell</summary>

Run `Get-FileHash -Algorithm SHA1 -LiteralPath "C:\Games\your-file.bin"` with your file’s actual path. Compare the result to this table. You can share the hash without sharing the file.

| US/Europe edition | SHA-1 |
| --- | --- |
| Rev A | `0711080e968490a6b8c5fafbb9db3e62ba597231` |
| First release | `fcd032ded2235171f51db316ad1b7688fbbdafe4` |

</details>

**A second window opened.** The player also opens a console for messages. Leave it open while you play. Exit from the game window after saving.

**Windows says a DLL is missing.** Extract the entire Windows ZIP again. Keep the executable alongside all four DLLs. The source archive is for building the program.

**The menus changed language but the story didn’t.** Choose a [text edition](#languages) separately. If you moved the translation file, point the game to its new location when prompted.

**Battles or places don’t change to 3D.** Update the graphics driver and try the shortcut again. The console window shows the reason. The rest of the game works without it.

**F1 doesn’t open Options.** Wait until you can move freely, outside battles, dialogue and transitions. If you changed the binding, double-click the executable and open **Options → Controls**. Select the device, choose **Restore defaults**, then **Apply changes**.

[Report a problem](https://github.com/carbiecarbie/psiimodern/issues/new/choose) without attaching ROMs, save files or your profile.
