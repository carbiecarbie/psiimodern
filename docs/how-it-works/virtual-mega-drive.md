# The virtual Mega Drive

When you take a step, the direction on the controller is only the beginning.
The game has to read it, decide whether the way is clear, move the party and
send the right pictures to the display. It may also decide to start a fight.
A small change in when the step happens can change that last decision.

## What runs the game

The target is a 1989 US Genesis with a discrete
YM2612 sound chip. The reference cartridge is US/Europe Rev A. The computer
reads the player's own cartridge file. The game still chooses the steps,
encounters, rewards, text and music.

**ROM run.** The original cartridge uses a Motorola 68000 for the main game
and a Z80 for drums. During startup the 68000 takes control of the sound
memory, copies a small program and its samples, and reads each byte back.
Only then can the Z80 play the drums. Asking for the memory and actually
getting it are two different events.

The player now runs the game in C++. It handles
startup, [display updates](display.md), [controller checks and pause](frames-and-late-frames.md),
[saves](saves.md), battles and the ending. It also handles the upload,
[music, effects and drum hits](music-and-effects.md#one-drum-hit).
The [tests](../../tests/drum_paths.cpp) can put either part back on its
original processor. They follow the same performance four ways and check
that even the little waits between sounds agree.

The player still remembers the numbers the original processor would
have held, including its position in the game and the next word it
had already read. The position selects a specific C++ step. If there
is no step for that position, the player stops and discards pending
save work. The original processors are available only to the tests.

An update for a new picture can interrupt a step as soon as the game
allows it. The [board](../../src/console/native_main.cpp) puts the
return address and the old settings on the stack so the game can
continue later. The video chip receives its acknowledgement between
the first and second writes. Reset takes a different path. It drops
the unfinished work and reads the starting stack and position again.

**ROM run, both US releases.** A [comparison](../../tests/native_run.py)
followed the first 180 frames with a reset and with sound running on
a separate thread, both with and without a reset. The two machines
agreed on register changes, memory traffic, pictures and sound over
these short runs. Longer histories cover different situations.

The [machine](../../src/console/machine.cpp) measures time in half ticks of
the console's master clock. Fourteen of those units make one 68000 clock.
A half step of the drum clock takes fifteen. The two clocks move in
and out of alignment. At a frame boundary the machine remembers how far
each chip has gone, including work that will only finish later.

## The first step in town

**ROM run.** In [one recording](../../recordings/new-game.rec), the party
starts at horizontal position 728. The player presses left. By the end of
the step the party is at 712. Those sixteen pixels of movement take sixteen
updates. The player can let go before the step finishes.

The control pad has more buttons than the game reads at once. The program
switches a signal and reads two groups of buttons. A press released before
the game reads that group can go unnoticed. When a recording is played
back, the same buttons change at the same instants. The game still gets to
decide when it looks at them.

**Reference emulator.** In a short pause test, the party stopped for 120
frames in both reference emulators. Pressing left during the pause did not
move it. A new press after resuming did. The local player reproduced that
sequence. Seeing the right destination is useful evidence, even when two
machines took different amounts of time to do some of the work.

## How a picture and a sound reach you

The [video chip](../../src/console/video.cpp) keeps patterns for small
squares of graphics. It draws two scrolling backgrounds, a window and
moving objects called sprites. It chooses which color is on top at each
point. Changing a color partway down the picture can affect the bottom
without changing the part already drawn.

**ROM run.** The game orders a transfer for the palette at $5C3C and a
second one for sprites at $5C64. A transfer from main memory can keep the
68000 waiting. For a fill, the video chip can repeat a value on its own.
The 68000 can keep asking whether it has finished. The checks distinguish
the time the request was made, the first word that moved and the end of
the transfer.

The [sound system](../../src/console/sound.cpp) combines the changing
levels of an FM synthesizer and a simpler tone and noise chip.
The digital reference keeps track of how long each level lasted.

**ROM run and inference.** The synthesizer gives each channel a turn
on the output pins. Even when the last drum value stays constant,
that channel's turn comes around about 53,267 times a second.
Reading the pins at 48,000 samples a second can turn this repetition
into a whistle at the difference between the two rates, about 5,267 Hz.
Holding the drum value alone reproduces the whistle.

For the [speakers](../../src/console/speaker.cpp),
combine a whole round of channels first. Filter the result before
converting it to the 48,000 stereo samples per second the computer expects.
A steady voltage fades to silence. A musical note at 5,267 Hz still plays.
The host can buffer the samples for the sound device. A slow computer
must never buy more time by changing the game's clock or dropping a note.

**Inference.** It is safe to work on the sound board on a separate PC
core up to a point the 68000 has already reached. Before sharing memory,
reading a chip, observing the whole machine or handing over a frame,
the player waits for the other core. The tests compare that work with
a run that takes the clocks one edge at a time. They also compare the
ordered transactions and every sample, including silence.

**ROM run.** During a battle at 4× speed, the computer has about 4.2 ms
to produce each frame on average. In one stretch the game checked that
the sound board had caught up 11,901 times in 51 frames. The game spent
106 ms in calls that let the PC put the waiting thread to sleep.
The sound device ran out of samples.
The [player](../../src/console/board.cpp) now checks a little longer for
a quick reply before it sleeps. Total time synchronizing the two threads
in that stretch fell from 135 ms to 16 ms on the test PC. A separate
comparison of the entire battle found the same sound samples before
and after this change.

## Doing the same work in less time

**ROM run.** Most of what the game does is wait. When its work for a picture
is done, it stays at $6B90 and checks again and again whether its request
is still open. The interrupt from the video chip clears it. In the recordings this was about 70% of all
instructions. Each turn of the wait leaves the game as it was. Only time
passes. The [machine](../../src/console/machine.cpp) takes many turns
together. It stops before the first moment when the video chip, the
controller or the sound board could notice, and still counts the small
delays that memory causes. A [test](../../tests/native_wait.cpp) plays the
same battle with and without this shortcut and compares the two.

The FM synthesizer repeats a pattern of 24 small steps. The player can
[work out the whole pattern at once](../../src/console/fm_fast.cpp).
Another [test](../../tests/sound.cpp) compares every output and everything
the chip remembers with the original library.

These shortcuts change how long the computer takes. They do not change
how long the console takes. The game sees the same clock, so an update
that was late is still late, and the next random number is the same.

## What a save remembers

**Reference emulator.** The program and the save occupy different parts
of the cartridge. During [one equipment change](../original-quirks.md)
the game tried to write a mark into the read-only program area. Both
references let the party carry on. The new armor worked and the save
stayed unchanged.

**ROM run.** The cartridge holds 8,192 bytes. There are four slots and
another copy of each one. The program uses checksums to detect damage.
On a fresh cartridge it can initialize all eight records before the
player has saved a character. On the tested repair routes one healthy
copy was enough for the game to restore the other.

The [Windows save store](../../src/app/save_store.cpp) waits for complete,
consistent pairs. It writes a temporary file and flushes it before replacing
the old one. If two different copies both pass the checksum, the game
can leave them different and later progress may never reach disk.
The same risk exists if both [slot markers](saves.md) are empty and
only one copy passes. The player keeps the suspect file and recovers
a verified backup or stops before play. A backup also takes priority
over a completely erased file. A second player cannot write the same
profile at the same time.
A save contains what the game wrote to the cartridge. Loading it starts a
new console session. A verification checkpoint also remembers processor
state and unfinished device work and belongs to its particular build.
The [slot checks](saves.md) explain how a reset can leave two good
checksums and two different records.

## Why the same cartridge can give different results

**ROM run.** When the party loaded a save in Paseo, the program was still
finishing the town when the video chip asked for the next update. In
Aukba it missed the same deadline. Four people in one town and ten in the
other used random numbers in a different order relative to the video
interrupt. The arithmetic was the same.

**Reference emulator.** Both outside emulators had finished that work in
time in those two cases. The first different starting numbers were visible
at frames 2,016 and 2,044 respectively. All three machines loaded the same
cartridge bytes and finished the requested step.

**Inference.** The checks with an independent model of the chips support
the local waits for the measured memory accesses. Taking some waits away
in an isolated experiment made the update arrive earlier. That explains
how the deadline can be crossed. It does not justify taking the waits
away in the player.

**Unknown.** We do not have a physical console capture of those power-on
phases or deadlines. A repeatable local campaign establishes what this
model does under those inputs. It cannot establish how every original
console handles every possible playthrough.

See [frames and late updates](frames-and-late-frames.md) and the
[technical comparisons](../development.md#comparing-the-three-machines).
