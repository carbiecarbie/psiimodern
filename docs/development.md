# How the game is checked

[Build the player](build.md) · [Inside the game](how-it-works/README.md) · [Coverage report](coverage.md)

A familiar-looking screen can hide a different result. A single extra frame can change which enemies appear on the next step. To check a change, we replay the same button presses and compare what happened, in what order and at what point in the game’s clock.

## Checks without a ROM

The [Windows workflow](../.github/workflows/ci.yml) runs 27 tests without a cartridge. It downloads the [pinned components](../tools/components.json) and prepares the reference chip sources separately from the game. It tests the processors and console model, controls, save protection, audio, video and verification tools.

To run those checks locally, use a new build directory. The [workflow](../.github/workflows/ci.yml) gives the exact preparation commands, versions and paths used on Windows. Keep the component directory, external source trees and test outputs outside the checkout. No game files are needed in a pull request.

## Local recording checks

The [recordings](../recordings/) describe button changes by frame. They contain a cartridge identifier and the digest of the starting save. The player checks both before starting. Open PowerShell in the repository and use a supported Rev A file for this example.

```powershell
.\build\psiimodern.exe --headless "C:\Games\your-file.bin" .\recordings\opening.rec
```

The player prints separate digests for pictures, stereo samples and the final save image. This mode leaves your profile alone. A tape that starts from a saved game needs a matching copy supplied with `--initial`.

In the controller test, a brief press entirely between two reads never reached the game. Holding that button let the next read pick it up. The chapter on [late frames](how-it-works/frames-and-late-frames.md) explains why this matters.

## Frame verification

The C++ player executes the game without 68000 or Z80 processors. Reference builds can still run the original instructions. The checks compare both sides at instruction boundaries, including clock position, memory changes, display transfers, sound and interrupts. Directed cases put an interrupt at different points inside a single instruction. Other checks replay longer stretches of play to catch changes that carry over from one scene to the next.

The [per-system totals](coverage.md) cover 19,235 main instruction sites and 93 sound sites on each supported release. For battles, scene figures and the ending, 4,067 main sites include 1,058 conditional outcomes, 190 indexed choices and 233 returns. An isolated test can reach a branch that a regular journey never visits. These counts don’t mean that every possible playthrough was tested.

## Sound selector bounds

The [selector checks](../tools/sound_selectors.py) follow music and effect requests from their producers to the tables read by the sound driver. Limits on the values that can reach a table matter as much as the number of available entries. The [control-flow walk](../tools/coverage.py) checks the index register, slot and destination. Tests cover what the identified cartridges actually send. They don’t establish that every possible edited score or altered game would be safe to run.

## Comparing the three machines

The project compares its own virtual console with BlastEm and Genesis Plus GX (GPGX). A handler entry is a visit to the code that services a screen update. The last two columns count entries where the update selector was zero. That can mean the game was still busy. The surrounding work tells us whether the update was actually late.

| Route | Video frames | Handler entries | BlastEm zeros | GPGX zeros |
| --- | ---: | ---: | ---: | ---: |
| Opening without input | 18,000 | 17,917 | 196 | 196 |
| New game through the first step | 3,900 | 3,785 | 250 | 250 |
| Town including 3,600 walking frames | 7,450 | 7,335 | 250 | 250 |
| Transition from town to the world map | 4,400 | 4,285 | 324 | 324 |
| First battle through the return to the field | 9,950 | 9,818 | 604 | 603 |

The first battle showed two late updates in both references, at frames 6,837 and 8,684. The tools also differed on the timing of some sound-chip reads. A change in the starting clock phase can affect the order of later random draws. No measurements of an original console settle every such difference.

## Android

The [Android project](../android/build.gradle) packs the same player. [Building it](build.md#build-the-android-package) needs nothing from the Windows build, and the Windows build uses nothing from that folder.

Its [workflow](../.github/workflows/android.yml) is separate from the Windows one. On Linux it runs the tests for saves, settings, digests and text, including a forced end at every step that changes the disk. Then it builds the unsigned package and runs every check that needs no key or cartridge. It fails if one of those tests didn't run.

[Another tool](../tools/compare_phone.py) plays the recordings on phones connected by USB and compares picture, sound and saves with Windows.

The package script can also build a trial app with `--trial`. It installs beside the player with files of its own. It can play a recording in the visible window with sound and run the save tests with the limits of an installed app. A release contains neither entry. [TrialActivity](../android/src/trial/java/org/psiimodern/game/TrialActivity.java) lists its choices, such as the 3D quality and the part of the recording to show.

A computer can draw the 3D views with OpenGL ES 3 as a phone does, if its driver offers it. Set `PSII_GRAPHICS_ES` to the height limit, 672 on phones, before running the `battle` or `explore` mode of [graphics_checks](../tests/graphics.cpp). View 5 makes every 3D picture late, to check that the automatic adjustment reaches the original picture and the game ends the same.

## Final verification

The release check covers both US/Europe editions. It compares 21 recorded routes, two later battles and their rewards, opening and battle audio, saves in all four slots in both directions and reloads after closing the game. Language checks use the original English edition, the Brazilian cartridge as a source of text and the separate translation.

The full check needs separately supplied cartridges, reference captures and save images. Those inputs are excluded from the distribution. The [paired runner](../tools/verify_builds.py) names the required paths. Its local configuration also uses `PSII_TECTOY` and `PSII_PT_BR` for the two additional text sources. Run the [cartridge-free checks](#checks-without-a-rom) if you don’t have those inputs.

### Every conversion milestone

The [test runner](../tools/test_suite.py) checks the expected test inventory, collects the reports and verifies the resulting evidence. Long comparisons can run alongside shorter jobs. The 50 isolated frame groups finish before the combined gameplay check, which also needs the sound and timing proofs. The paired run records elapsed time separately from the individual stages because the stages can overlap.

The two builds use fresh directories. The local one supplies the distributed player. A second build checks the tests that need no cartridge. Afterward, `--recheck` checks that sources, executable identities and results still match the recorded run. It cannot turn an incomplete run into a pass.
