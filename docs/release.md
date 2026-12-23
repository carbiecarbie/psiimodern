# PSIIModern 1.1.1 for Windows x64

[Download the Windows ZIP](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Windows-x64.zip) · [Player guide](play.md) · [Português do Brasil](release.pt-BR.md)

Version 1.1 adds new ways to see **Phantasy Star II**. The adventure underneath is the same one: the original rules, luck, pace and music. Everything new starts off, except the sharper picture under Windows display scaling.

## Fixed in 1.1.1

- **3D and the CRT effect refused on some graphics cards.** Version 1.1.0 could say that OpenGL 3.3 was missing even when the card had it, as [reported](https://github.com/carbiecarbie/psiimodern/issues/1) on an AMD Radeon. The player required a feature that many AMD drivers on Windows don't offer. It no longer does.
- **A clearer notice.** If 3D or the CRT effect can't be turned on, the player now shows the reason.

The fix was checked with simulated drivers and on one NVIDIA card. It hasn't been tested on an AMD card. If you still see the notice, please [send the reason it shows](https://github.com/carbiecarbie/psiimodern/issues/new/choose).

## What's new in 1.1

- **Battles in 3D.** Every fight, built live from the pictures in your cartridge. Press **B** or click the left stick to switch, even in the middle of an attack. [More](play.md#battles-in-3d)
- **Exploration in 3D.** Towns, dungeons, caves and the open world gain height, light and shadow. Same shortcut. [More](play.md#exploration-in-3d)
- **New in-game windows.** An optional interface for dialogue, menus and combat, with animated HP bars and a look into the party's bags. Press **V** or **Y** to switch. [More](play.md#in-game-windows)
- **Picture and sound.** Picture size (**Exact**, **Fit** or **TV 4:3**), a **Monitor** or **TV** CRT effect and a volume control.
- **Fullscreen.** Now always a window without borders, so you can move to another program right away.

## Changed since 1.0.0

The **Transparency** option is gone. Your saves and settings carry over. If you turned Transparency on, it is simply dropped.

## Before you play

- Bring your own unmodified **US/Europe ROM**, first release or Rev A. Extract the whole ZIP into a new folder, open `psiimodern.exe` and choose **Select ROM**.
- 3D views and the CRT effect need a graphics card with **OpenGL 3.3**. Without it the player keeps the original picture. They were tested on one NVIDIA card. AMD and Intel graphics and modest computers haven't been tested.
- The sound can break up for a moment if other programs are loading the processor, more easily at 4×.
- Both ROMs share the same four slots. [Back up your profile](play.md#saves) before upgrading if you want to be able to go back.

[Source bundle](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Source.zip) · [Build instructions](build.md) · [Credits and library sources](credits.md) · [Known quirks in the original](original-quirks.md)
