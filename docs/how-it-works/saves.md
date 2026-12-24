# How four saves share one cartridge

**ROM run.** The first time you see the menu, the cartridge may already
contain eight complete records. All four choices can still look empty.
The game prepares two copies of every slot before you ever reach the
save desk. A separate mark says whether a slot contains a party.

## Starting a party

**ROM static.** On the first trip through the opening menu the game
prepares the party at `$89EE`. It records the starting area and position
three times, sets the balance to 200 mesetas and visits eight character
records. Each gets starting values from the cartridge. The current and
maximum amounts of each resource start out equal. Returning to the
menu can skip this preparation.

The menu at `$D13A` checks whether a message, window or selection still
needs attention. It can wait, return to the title or move to the next
question. The list of choices, the keyboard highlight and the insertion
point in the name each have their own [object](display.md). Moving the
highlight changes which symbol is selected. Moving the insertion point
changes where the next symbol belongs.

The grid at `$15D6` has four rows of seventeen positions. Some positions
are empty. The cursor wraps around an edge and skips gaps. A new press
can move it at once. Holding a direction has a separate repeat delay.
Text and symbols come from the player's cartridge.

**ROM run.** The [cursor checks](../../tests/frame/menu.h) start on
each of the 29 selectable positions. They compare all four directions
with a new press, a held press still waiting and a held press due to
repeat. The [opening checks](../../tests/frame/opening.h) compare all
eight starting records and the return path that keeps the existing party.

## What the desk writes

**ROM static.** Before writing anything, the [counter](towns-and-events.md)
looks for the occupied mark at `$B54C`. An occupied slot needs permission.
If you refuse, it returns to the earlier question. At `$B5A4` the game
remembers the party's location and the leader's level. If all four
positions in the name are empty or spaces, it reads the previous name
from the chosen slot at `$B5DE`. One other symbol is enough to keep the
new name. The game then sets the occupied mark.

**ROM run, both US releases.** The [desk cases](../../tests/frame/transactions.h)
tried all four slots. A refusal kept the entire cartridge save intact.
Each accepted change appeared in both copies of the chosen slot and
left the other three alone. Reloading restored all 926 data bytes.
Declining to keep playing after a save can
[restart the game](../original-quirks.md#the-save-desk-can-restart-with-old-returns-still-on-the-stack).

**ROM static.** At `$D610` the game writes the chosen record, then its
partner. The first four records occupy the first half of the cartridge's
8,192 writable bytes. The partners occupy the second half. Each record
takes 1,024 bytes. The program steps two addresses for every byte because
only one side of the cartridge bus carries save memory.

| Bytes in one record | Length | Contents |
| --- | ---: | --- |
| 0–511 | 512 | Eight character records, including experience and inventories |
| 512–767 | 256 | Persistent flags and other game state |
| 768–925 | 158 | Party and world state, including position, money and the occupied mark |
| 926–927 | 2 | Sum of the first 926 bytes, keeping the low 16 bits |
| 928–1,023 | 96 | The game's identification pattern, called the signature |

At `$D71E` loading restores three blocks to their places in work memory.
The last block includes the sum and signature. A cartridge save lets a
freshly started game rebuild the party. A test checkpoint also holds such
things as the current instruction, pending screen transfers and sound
timing. It belongs to its particular build.

## Two ways to check a slot

**ROM static.** The signature answers whether the game recognizes a
record. At `$D700` the game checks the first signature, then the second
if needed. When both fail, it initializes the pair. A matching signature
does not establish that the character data is intact.

Later, at `$D20E`, the game looks for the occupied mark on either side.
For an occupied slot it compares each stored sum with the sum it computes
at `$D676`.

| What the game finds | What happens |
| --- | --- |
| The two sums pass | The game leaves both records alone, even if their contents differ. |
| One sum fails | At `$D6D4` the game copies the entire other record over the failing one. |
| Both sums fail | The game writes the current prepared data to both copies. |

**ROM run.** The [slot checks](../../tests/frame/menu.h) cover each of
these combinations, first and last signature bytes, cancel and overwrite.
The [cross-release check](../../tests/cross_release.py) saves all four
slots on each US release and opens each one with the other cartridge
after a fresh start.

## When the file on disk changes

**ROM run.** The virtual cartridge changes immediately, one byte at a
time. The [console](../../src/console/machine.cpp) considers a disk update
at a picture boundary. All four pairs must agree byte for byte and pass
their sums. The current instruction must finish successfully. A reset
can cancel it. If the game has made no writes on an empty profile, there
is no save file to create.

The [store](../../src/app/save_store.cpp) allows one writer.
It keeps the previous consistent image as `psii.sav.bak`, writes and
flushes a temporary file and replaces `psii.sav`. If the file cannot be
used on the next launch, the store can preserve the suspect file and
restore a consistent backup. Without a safe recovery it reports the
problem.

**ROM run.** A single bad sum in an occupied pair can be left for
the game to repair. In an empty pair, a damaged byte can leave both
occupied marks clear and both signatures intact. The game then skips
the sums and the damage can prevent a later save to a different slot.
The [file check](../../src/console/cartridge.cpp) sends such a file
through backup recovery before play. With no usable backup it leaves
the files in place and stops.

**ROM run.** Resetting between the two copies of a desk save can leave
a new party on one side and an empty slot on the other. Both sums pass.
In the [reset test](../../tests/cross_release.cpp), saving a different
slot afterward succeeded in cartridge memory. The earlier disagreement
still prevented a complete disk update. Closing reported the incomplete
write and reopening the profile found the last complete file.

**On Android.** The same store writes to the app's own folder. Its
[file layer](../../src/app/platform.h) has one side for Windows and one
for Linux and Android. The order of the steps belongs to the store, so
the previous image is always safe before `psii.sav` is replaced. This
matters more on a phone, where the system can end an app at any moment.
The [interruption test](../../tests/save_store.py) ends the program at
every step that changes the disk and opens the files again. It finds the
old save or the new one, never a mixture. It passes on Windows, on Linux
and inside the app on two phones. Leaving the game writes no save. Only
the game itself does, at the desk.

**Unknown.** A passing sum cannot tell which of two different records is
newer. There is no reliable choice between them from that sum alone.
Keep the save and its backup together when copying a profile.

## How the optional map follows a save

**PSIIModern option.** Imagine saving in slot one, exploring a dungeon
and saving in slot two. Both slots may still contain the same party
with the same name. The two maps differ. Loading slot one should put
you back before the trip, with only the discoveries you had then.

The [map store](../../src/app/map_store.cpp) watches which slot the game
actually reads or writes. It keeps the current trip apart from a snapshot
for each completed save in cartridge memory. A reset can cancel a write
between copies. Conversely, a completed save can survive in memory until
a later frame publishes several changes together. A load during that gap
uses the record the game actually read.

On disk, `maps.dat` holds the map snapshots and `maps.bak` accompanies
the previous cartridge file. Each slot carries a fingerprint of its game
record. Before a file replacement the map store prepares the old and new
choices together. The replacement file's identity tells it which one to
keep after a crash. Saving with identical cartridge bytes can still replace
the map alone. A map with no trustworthy match starts empty with a warning.
A missing map does not prevent playing an otherwise valid save.
