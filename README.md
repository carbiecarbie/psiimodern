# ![PSIIModern · Phantasy Star II](docs/images/PSIIModern.png)

<h3 align="center">🌐 <a href="README.pt-BR.md">Ler em português do Brasil</a></h3>

**[Download for Windows x64](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-1.1.0-Windows-x64.zip)** · [Player guide](docs/play.md) · [What's new in 1.1](docs/release.md)

Play **Phantasy Star II** on Windows, from Rolf’s dream to the end of the adventure. The original Mega Drive and Genesis rules, graphics and music are all here. If you used to draw dungeon maps on graph paper, you can now let the game trace your route as you go.

The download includes a **new Brazilian Portuguese translation from Japanese**. [See how to turn it on (20-second video)](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Portuguese.mp4).

You’ll need your own **US/Europe ROM** (first release or Rev A), unmodified and uncompressed. The translation works with either release.

| Exploring town | Battle | Finding the way back |
| :---: | :---: | :---: |
| ![Rolf and Nei walking through town](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Town.png) | ![The party facing three enemies](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Battle.png) | ![Dungeon map with arrows back to the entrance](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Map-EN.png) |

| Battles in 3D | Exploration in 3D |
| :---: | :---: |
| ![A fight seen in 3D](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Battle-3D.png) | ![A town seen in 3D](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Explore-3D.png) |

## Play

1. Extract the whole ZIP to a folder and open `psiimodern.exe`.
2. Press **Enter** on **Select ROM** and choose your file.
3. Choose **Play**. At the title screen, press **Enter** for Start. Use the **arrow keys** to move and **D** to confirm in the game.

Using a controller? Press **A** in the launcher. Once the game starts, **B** is the Mega Drive’s C button. [Options → Controls](docs/play.md#controls) lets you reassign buttons.

**New in 1.1.** An optional [interface for dialogue, menus and combat](docs/play.md#in-game-windows). Press **V** on the keyboard or **Y** on a controller to switch while playing.

## Optional settings

The game starts with the original settings. Open **Options** before playing or press **F1** while walking around.

- **Dungeon map.** Turn it on before you enter. Press **M** to open the map. Mark a fork in the path or look for a way back to the entrance.
- **Game speed.** Tap **Tab** to cycle through 1×, 2× and 4×. The music keeps its usual tempo.
- **Battles.** Adjust random encounters, experience and mesetas separately. Story battles still happen.
- **3D views.** Press **B** or click the left stick during [a fight](docs/play.md#battles-in-3d) or [a walk](docs/play.md#exploration-in-3d). The rules and the pace stay the same.
- **Picture and sound.** Choose the picture size, a CRT effect and the volume.
- **Read in Portuguese.** Under **Text**, choose **PT-BR · From Japanese** and open the file in `translations`. The [TecToy edition](docs/play.md#languages) is also supported.

[See the controls, save location and all settings](docs/play.md) · [Download the trailer (MP4)](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Trailer-EN.mp4)

## Inside the game

PSIIModern is a fan-made, open-source rewrite of the game in C++. Your ROM supplies the graphics, maps, music and original text. You don’t need to install an emulator.

Curious about [when a battle starts](docs/how-it-works/encounters.md) or [how the game decides what you earn](docs/how-it-works/rewards.md)? [Explore the guides](docs/how-it-works/README.md) or [build the player yourself](docs/build.md).

[Contribute](CONTRIBUTING.md) · [Report a problem](https://github.com/carbiecarbie/psiimodern/issues/new/choose) · [PSModern for the first game](https://github.com/carbiecarbie/psmodern)

Code licensed under [GPL-3.0-or-later](LICENSE). [Credits and notices](docs/credits.md). Phantasy Star is a trademark of SEGA. This project is unaffiliated with SEGA.
