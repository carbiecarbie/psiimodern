# Playing PSIIModern on Android (beta)

[Home](../README.md) · [Português do Brasil](android.pt-BR.md) · [Install](#install) · [Controls](#controls) · [3D](#3d-views) · [Saves](#saves) · [Limits](#limits-of-the-beta)

The Android version runs the same game as the [Windows version](play.md), with buttons on the glass. This page covers what is different on a phone.

## What you need

- A phone or tablet with **Android 7.0 or later** and a 64-bit ARM processor. Most phones of recent years have one.
- Your own unmodified **US/Europe ROM**, first release or Rev A, on the phone. [Which ROM works?](play.md#troubleshooting)

This version was tested on a Galaxy S24 Ultra. A Galaxy A54 ran an earlier build. Other phones should work, but nobody has tried them yet.

## Install

1. On the phone, [download the app](https://github.com/carbiecarbie/psiimodern/releases/download/v1.2.0-beta.1/PSIIModern-1.2.0-beta.1-Android-arm64.apk). Other versions are on the [releases page](https://github.com/carbiecarbie/psiimodern/releases).
2. Open the downloaded file. Android asks whether your browser may install apps. Allow it, go back and choose **Install**.
3. Open **PSIIModern**. Tap **C** on **Select ROM** and pick your file.
4. Choose **Play** and tap **Start** at the title screen.

**The ROM isn’t in the list?** Tap the menu at the top left of the file picker, choose the name of your phone and open the folder where you put it. The Downloads list can show a folder copied over USB as empty.

The app keeps its own copy of the ROM, so you can move or delete the original file afterwards. It asks for no permission and doesn't use the internet.

**To update**, install the new file over the old version. Don't uninstall first. [Uninstalling deletes your saves](#saves).

Google plans to [ask for one more step](https://developer.android.com/developer-verification/guides/faq) in 2027 before Android installs apps from developers who haven't registered with it. This project isn't registered.

## Controls

**A**, **B** and **C** are the Mega Drive buttons. **C** confirms and **B** backs out of most menus. Tap **C** while walking to open the field menu.

| Button | What it does |
| --- | --- |
| Direction pad | Move. You can slide your thumb without lifting it. |
| Start | Start, or pause in town |
| Options | Open the settings while you can walk freely. It is dimmed at other times. |
| 1×, 2×, 4× | Change the speed |
| Bags | Look into the party's bags, in [Enhanced windows](play.md#in-game-windows) |
| Map | Open the [dungeon map](play.md#finding-your-way-around), once you turn it on in Options |

In the app's menus, the map and the bags, the same buttons show what they do there. Hold the phone upright or on its side. The buttons move to fit and never cover the original picture.

- **Android's Back** goes back in menus, the map and the bags. While walking, it opens Options. It never closes the game.
- **If a swipe from the edge doesn't go back or home**, swipe again. The first one only shows Android's bars, so that a thumb near the edge can't interrupt a battle.
- **For Original or Enhanced windows**, open **Options → Windows and 3D → Game windows**.
- **With a controller or keyboard**, the buttons leave the screen at the first press. The first touch only brings them back. [All shortcuts](play.md#controls) work the same as on Windows. While a controller is connected, **Options → Gamepad** lets you reassign its buttons.

## Reading in Portuguese

The app follows the language of your phone, and the game itself starts in English. Change either one in **Options → Language**. In the first menu, **A** also switches the app.

To read the story in Brazilian Portuguese, download the [translation from Japanese](https://github.com/carbiecarbie/psiimodern/raw/main/translations/PSIIModern-pt-BR-2.psiitext) to the phone. Then open **Options → Language**, go down to **Game text**, choose **PT-BR · From Japanese** and pick that file. Your own Brazilian TecToy ROM works too. [More about the editions](play.md#languages)

## 3D views

> The beta you can download now, 1.2.0-beta.1, doesn't have these views yet. They come with the next version.

[Battles](play.md#battles-in-3d) and [exploration](play.md#exploration-in-3d) can be seen in 3D, as on Windows. Orders, luck, pace and sound stay the same. Both start off. Turn them on in **Options → Windows and 3D**, under **Battle view** and **Exploration view**.

- **Sideways**, a 3D battle fills the screen behind the buttons. **Upright**, it stays above them.
- **3D quality** starts at **Light**. In our trials it kept the pace at 1× and 2× on both the S24 Ultra and the A54. **High** adds reflections, glow and smooth edges, and was too much for the A54.
- **Automatic adjustment** starts on. If the phone can't keep the game at full speed, the app goes from High to Light and then to the original picture. Your choice stays saved, and Options says when the 3D is reduced. A slower speed brings the 3D back if it fits there. To try again at the same speed, choose the view again or restart the app.
- **Requirements.** 3D needs OpenGL ES 3. Without it, the app says why and keeps the original picture.

## Leaving and coming back

The game stops, in silence, when you change to another app, lock the screen or get a call. It goes on from the same point when you return. On a split screen it keeps running.

**Save at a desk in the game before you leave for long.** Android can close an app it hasn't shown for a while, and you go back to your last save. Your saves and settings aren't affected.

## Saves

The four slots and your map discoveries live in the app's own folder. **Uninstalling the app or clearing its data deletes them.** Copy them to a computer now and then.

To move your progress between the phone and Windows:

1. Save at a desk in the game. Close the game on both sides. On the phone, choose **Quit** in the first menu or swipe the app away from the list of recent apps.
2. Connect the phone to the computer with a USB cable. On the phone, tap the USB notification and choose to transfer files.
3. In File Explorer, open the phone and then **Internal storage → Android → data → org.psiimodern.game → files**. The folder exists after you open the app once.
4. On the computer, press **Win + R**, paste `%APPDATA%\PSIIModern\shared` and press **Enter**.
5. Make a copy of both folders somewhere else. Copying over a save replaces all four slots.
6. Copy `psii.sav` to the other folder, and `maps.dat` with it if it exists. If Windows says a file with the same name is already there, choose to replace it.

Leave `launcher.txt` where it is. It holds the settings and file locations of each device. The phone's own file manager usually can't open this folder.

## Limits of the beta

- **No CRT effect.** It is only on Windows for now.
- **4× is too much for many phones.** On the A54 the sound breaks up. At 1× and 2× it keeps pace. The S24 Ultra manages 4× too, but after a few minutes in a row its sound may break up as well. If 2× stutters, turn off the phone's power saving.
- **No suspend.** The game can't store the exact point where you stopped. Save at a desk.

## Reporting a problem

[Open a report](https://github.com/carbiecarbie/psiimodern/issues/new/choose) with the model of your phone and what you were doing. The folder with the saves also has `report.txt`, about the last time you opened the game, and `report-previous.txt`, about the time before. They list the phone's model and Android version, the sound device, the speed of the game and any errors. Attach the one that matches. Never attach ROMs or your saves.
