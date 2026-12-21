# How the game plays music and sound effects

Imagine a tune playing in town. The player opens a menu and hears a
short sound. The tune has to keep its place while the effect uses one
of the same channels. The game keeps separate records for the music and
effects, even when they share an instrument on the sound chip.

## From a request to the first note

**ROM static.** The [request routine](../../src/game/tracks.cpp) at
`$5E0A` compares a selection with the last one it remembers. A repeat
returns immediately. For a change, the game puts the new number in
`$FFD004` and then remembers it in `$FFF640`. Some effects, including
the one at `$F27E` during a victory, go straight to the queue.

**ROM run.** The order matters. The [interruption tests](../../tests/music_requests.h)
let the display interrupt the game between the two writes. The sound
routine can already read and clear the new request. When the interrupted
routine finishes, it remembers that selection without queuing it again.
An interruption just before the first write leaves the new request for
the next update.

**ROM static.** At `$5B06` the display interrupt calls the
[sound update](../../src/game/tracks.cpp). The update checks whether
playback is suspended. It can examine up to three queued requests at
`$BA364`. Priority helps decide which one to play. At `$BA3CC` the
selected number can start a song or effect, stop effects or begin a fade.
The game reads the tempo, the starting positions and the track settings
from the cartridge.

## How a track keeps its place

**ROM static.** The game checks six music records and four effect
records. Each is 48 bytes long. A record remembers the position of
the next byte in the song, the time left on the note and details such
as pitch and volume. When the tempo counter runs out, `$BA622` can add
a tick to the music tracks. An effect can keep its own pace.

A track can give a note and a duration, or reuse the last duration.
There are separate ways to describe a drum hit, a pitch chosen from a
table and a pitch given directly. A changing pitch can slide or follow
an envelope, a sequence of adjustments to the note. The
[pitch and stereo routines](../../src/game/pitch.cpp) can update a
note while the track waits to play the next one.

The stream also contains commands. A command can select an instrument,
change stereo placement, repeat a passage or play a shorter pattern
and return. The pattern keeps its own return positions in the track.
Those positions are distinct from the processor's record of which
routine to return to.

## Why stopping a track takes two returns

**ROM run.** In the [command tests](../../tests/music.cpp) the track
reader calls the routine at `$B9EDE`. That routine calls one of 32
commands at `$B9EEA`. The processor has now saved two addresses.

| What happens | Where execution continues |
| --- | --- |
| The command returns normally at `$BA1C4` | At `$B9EEE` the game reads one more byte, then goes back to the track reader. |
| The command stops the track | At `$BA1FA` the game removes the inner address. At `$BA1FC` it returns straight to the track reader. It reads no extra byte. |

Five track readers use this mechanism. They return to different places.
The [bounded replay](../../tests/sound_prefix.py) observes the fifth
return, to `$B9BB6`, 18 times in 16,000 frames. The ordinary example
at `$BA1C4` comes from a directed input.

## How instruments share the hardware

**ROM static.** An FM instrument combines four sound generators called
operators. Some feed others and some contribute directly to what we hear.
The instrument's algorithm chooses that arrangement. At `$BA832` the
game loads 26 register settings. It remembers the arrangement and levels.
At `$BA8B8` one of eight choices determines which levels to adjust when
the volume changes. Several choices change the same set of levels.

An effect can mark the underlying music channel as borrowed. The game
can still update the music's record while suppressing writes to the chip.
At `$BA776` it can recover the previous instrument. A fade at `$BA726`
gradually increases attenuation, making notes quieter. The silence
routines at `$BA7B4` and `$BA7F4` address the FM chip and the simpler
tone and noise chip, the PSG.

**ROM run.** On the original console the Z80 plays drum samples. The 68000
posts a drum request at `$B99CE`. The two processors also need access to
the same FM chip. The [output routines](../../src/game/instruments.cpp)
make three different checks.

1. At `$BAA9A` the 68000 waits for control of the shared bus.
2. At `$BAAA4` it checks whether the Z80 was partway through its work.
   If so, it releases the bus, waits and asks again.
3. The FM chip can still be busy. The game reads its status around
   register writes. A full instrument load can keep the bus through
   many writes.

The [board tests](../../tests/music_board.h) resume the game during
each kind of wait and while the 68000 holds the bus. They compare the
following transfers, samples and clocks through the next random draw.

## One drum hit

**ROM run, both US releases.** Before you hear anything, the
[loader](../../src/game/music.cpp) at `$5DB8` copies 6,830 bytes from
`$BDC2A` into the console's sound memory. The copy includes the little
program that played the drums on the Z80. The game immediately reads
back each byte. If a byte comes back wrong, it writes that same byte
again before moving on. The C++ player keeps all those transfers.

Imagine tapping a drum while the previous hit is still fading. The game
has room for one request at a time. The [drum player](../../src/game/drums.cpp)
looks for it at the very last byte of sound memory, `$1FFF`.

1. The highest bit tells it to start. Seven other bits select a sound.
   It takes the first one it finds, starting at the low end. With none
   set it picks the eighth sound. Some choices use the same recording at
   different speeds.
2. It remembers where to start, how many bytes to play and how long to
   wait between them. It clears the request, waits, then reads one byte
   from the recording and halves its value.
3. It tells the FM chip which control to use, checks until the chip is
   ready, then writes the value. The chip turns a succession of those
   numbers into a changing sound level. A flag at `$1FFD` tells the main
   game when this pair of writes would be unsafe to interrupt.
4. If more bytes remain, it checks for a new request. A nonzero byte
   interrupts the hit. A byte with the high bit clear can therefore stop
   a hit without starting another one.

**ROM run, directed cases.** In [one test](../../tests/drum_trial.cpp)
the chip answered “busy” three times before accepting the first sample.
Another [check](../original-quirks.md#a-drum-can-read-past-the-upload)
shows why the player must look in sound memory each time it needs a byte.
The [clock](../../src/game/drum_clock.cpp) remembers even a half-finished
read while the main game waits for the bus.

## Why a tiny delay matters

**ROM run.** In the battle recording, one request becomes active 4,966
half ticks before the end of frame 5,876, counting from zero. It remains
active for another 1,194. A picture can finish during a sound operation.
The [live check](../../tests/live.cpp) follows the next two random draws
and the subsequent controller reads. Waiting until the picture ends to
finish all sound work would change the order of events.

**Reference emulator.** On the first busy loop at `$BAA36`, the local
machine reads busy six times and the two external emulators each read
it five times. Replaying each set of timings independently reproduces
the difference. See the [comparison](../development.md#comparing-the-three-machines)
and the [original quirks](../original-quirks.md).

**Unknown.** The tests do not establish every possible sequence of effects
over a whole playthrough or the exact phase of a physical console. The
[coverage report](../coverage.md) distinguishes isolated instructions from
complete commands and recorded play.

## When the game runs faster

At 4× a minute in the game takes
about fifteen seconds for the player. You hear fifteen
seconds of the tune. The music keeps its place when you return to 1×.

**PSIIModern option.** The game still makes every sound calculation.
Some of those calculations affect when it checks a button or draws a
random number. On the first acceleration, the [player](../../src/app/playback.cpp)
waits for a new sound update, when the previous one has finished. It
copies the instruments, tracks, drums and even the unfinished fraction
of the next stereo sample. This copy makes the sound you hear.
It also keeps the recent samples used by the
[speaker filter](virtual-mega-drive.md#how-a-picture-and-a-sound-reach-you).

The game decides which requests win. Suppose a battle begins and the
player chooses a command before the next beat. The copy receives the
new tune and the effect in order. It can start another effect between
updates without making the music count an extra beat. It keeps playing
at the normal rate after you switch back. Restarting the console gives
the game control of the sound again during startup.

**ROM run, both US releases.** Pressing Start in town requests a short
pause sound. One of its last instructions at $BA06A turns down the
channels and tells the driver to stop updating them. The sound chips
can keep playing a note until they receive that instruction.

**PSIIModern option.** At 4× the game can reach that stop while the
copy is still playing the cue. The copy lets its own cue finish and
silence the channels. A successful resume at $5E62 lets the driver
run again. The game checks this before accepting a sound request.
The player carries that permission along with the request in case
the copy reached its stop between the check and the request.

**ROM run, both US releases.** The [playback checks](../../tests/playback.cpp)
compare the sound update crossing battle frame 5,876 and exercise speed
changes over 425 frames. The game state and its internal digital audio
matched ordinary play. Separate directed cases compare the audible
samples and chip state with the normal game routines for selected requests.

**PSIIModern option.** The copy has a safety limit of one frame of work
per call. Sometimes it reaches the place to start the next tune before
the game's request is due. The sound chips keep playing until that instant.
The time spent waiting leaves the remaining work allowance unchanged.

**ROM run, directed cases on both US releases.** A selection near the
end of a frame crossed the old limit while still playing a valid tune.
The [regression checks](../../tests/playback.cpp) compare the delivered
samples and those kept for later against the ordinary sound routines.
They also force a call to run too long and check the exact step that
stops it, with and without the wait.
