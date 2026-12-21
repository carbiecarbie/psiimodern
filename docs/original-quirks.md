# Original behavior worth keeping

## The inventor overwrites a request

**ROM run, both US releases.** The [directed cases](../tests/game_text.cpp)
started the inventor at $C8CA with and without item 4. The request at
$C8D0 sets $0B08. The write at $C8D6 replaces it with $0B01 before the
reader runs. The same sequence occurs with Portuguese selected. Switching
text does not install the Brazilian inventory branch.

## A long equipment message reaches sound memory

**ROM run, directed cases.** With all eight requested items present,
the search at $CF44 reached message $1690. Starting the reader at $110EE
wrote 1,056 bytes from $FFCD40 in English, past $FFD000, and 697 in
Portuguese. A leading break adds two bytes. This test used an isolated
memory image. It establishes the writes, not an audible effect or the
frequency in ordinary play. The original English reader is unchanged.

**ROM static and directed read.** A forced $0D05 request reads past
the start of the next bank before a stop marker. The service at $C07A
through $C116 requests $0D01 through $0D04. No ordinary route to
$0D05 was established. The option keeps the original indexing.

## One meseta can take the balance past eight digits

**ROM static, both US releases.** The [credit routine](../src/game/transactions.cpp)
at `$D006` adds the amount to the party's money. At `$D00A` it tests
the amount received. A payment of at least 99,999,999 sets the balance
to 99,999,999. For a smaller payment the game keeps the sum, even if
it now exceeds the eight places in the balance window. Shops and
cash chests can call this routine. A [victory](how-it-works/rewards.md)
uses its own arithmetic.

**ROM run, both US releases.** Starting at 99,999,999 and receiving one
left 100,000,000 in memory. Receiving 99,999,999 from the same starting
point left 99,999,999. The [transaction checks](../tests/frame/transactions.h)
use constructed balances. How often a player could reach this point
in normal play is unknown.

## The save desk can restart with old returns still on the stack

**ROM static, both US releases.** When you finish saving and choose
to stop playing, the desk at `$B654` blocks interrupts. At `$B65E` it
resets the user stack pointer, one of two pointers available to the
processor. The game is using the other one. The jump back to startup
at `$B660` leaves two return addresses in memory.

**ROM run, both US releases.** The [save replay](../tests/cross_release.cpp)
followed the overwrite and restart through `$0206` without a console
reset. A [directed test](../tests/frame/town_exit.h) supplied the
completed room setup twice, preserving the stack from one visit to
the next. The first restart began eight bytes below the starting
position and the second another eight below that. Both old calls
remained in memory. Neither resumed. The test makes no prediction
about a long series of restarts.

## Two placements can share one place in the list

**ROM static, both US releases.** In area 17 the game can add an
object at `$0BD8` and another at `$0BF6`. Each has its own flag.
The position in the [object list](how-it-works/exploration.md#arriving-in-a-new-place)
stays the same between those two writes. When both run, the second
object replaces the first before the game draws either one.

**ROM run, both US releases.** The [placement test](../tests/frame/map_objects.h)
supplied all four flag combinations. With both flags clear, both writes
reached `$EA80`. The second identifier remained and the next record
was empty. With only the second flag set, the first identifier remained.
With both flags set, neither write ran. Which combinations occur in
ordinary play is still unknown.

## A step can still be checked after a scripted fight is requested

**ROM static, both US releases.** One event can set the enemy group
and request a fight at `$8212`. On returning from the event the map
still calls the [danger check](how-it-works/encounters.md#when-the-story-calls-for-a-fight)
at `$7DA0`. A qualifying step with a winning roll can write the
enemy group again at `$117FC`.

**ROM run, both US releases.** The [event test](../tests/frame/map_events.h)
supplied the four matching flag pairs and a pending step together.
One roll kept the scripted group. Another replaced it. Both led into
combat. The same test with random encounters off kept the scripted
group and still drew the number for the step. Whether the two requests
can coincide in normal play remains unknown.

## Waiting for travel can leave the pad unread

**ROM static, both US releases.** The request at `$A240` is followed
by a check at `$A246`. The branch at `$A24C` repeats the check until
the sound status at `$D009` equals `$80`. The sound update can return
early while `$D012` is set. The vertical interrupt can skip the
controller reader when `$F62A` is zero. The [field routine](../src/game/field.cpp)
keeps both the read and the branch, including the time between them.

**ROM run, Rev A.** In the bounded local comparison after the sword,
`$D012` remained `$38` while the main pause flag was clear. All
3,762,943 status reads returned `$C1`. The last controller read
preceded the first check. The next 785 interrupts ran without a
controller read. Both implementations ended the segment at `$A24C`.

Another preserved input sequence from the same starting point
paused and resumed before selecting the item. At `$5E62` the
sound pause flag cleared. The first check at `$A246` then found
`$80` and the program continued. This observation does not establish
which earlier sound request produced that value.

**Reference emulator.** BlastEm and Genesis Plus GX ran the same
two short power-on attempts with an earlier save. Neither party
reached the required area during the selected inputs. No sampled
position in the program showed the wait.

**Unknown.** Neither external reference has confirmed the same
entry state. The [field menu chapter](how-it-works/field-menu.md#when-the-picture-stops-responding)
explains the limits of these two observations.

## Healing at full health can still cost an item

**ROM static.** The [item routine](../src/game/field.cpp) at `$9F56`
can accept a living target who has full health. The jump at
`$9FC0` reaches the removal at `$AEA8` before the limit check at
`$A010` and the change to health at `$A016`. Reaching the limit does not return the item.

**ROM run, Rev A.** In a new game the first member bought the first
healing item at the starting town's supply shop. The inventory grew
from three items to four. Using it on the buyer reduced the list to
three, even though health was 19 out of 19 before and after.

## Giving an item to its owner can reorder the bag

**ROM static, both US releases.** The [transfer routine](../src/game/field.cpp)
checks the recipient and bag space before comparing the giver and
recipient at `$A314`. A match keeps a different message but leaves
the transfer decision alone. An accepted transfer still removes the
item at `$A35C` and appends it at `$A360`.

**ROM run, both US releases.** The [field test](../tests/frame/field.h)
supplied the first item of a two-item bag and the owner as recipient.
Item 17 moved behind item 18. Choosing a different member instead
moved item 17 to that member's empty bag. Item 12 stayed in place
in both cases because its own check at `$A2F2` refused the transfer.
These tests supplied choices directly.

## The last letter can leave a message busy

**ROM static and ROM run, both US releases.** The end check at
`$9608` can stop fast drawing without releasing the message reader.
In a [forced test](../tests/frame/window.h) the game reached the end
marker after clearing the text area. On the next visit the game cleared the speed setting at `$CD20`, kept its place on that
marker and left `$CD10` set. The panel at `$F7C2` still has to deal
with the message. The reader at `$110EE` waits while that mark is set.

## Confirm can win over cancel

**ROM static, both US releases.** A panel using the choice routine
at `$11064` checks a new confirm press before testing cancel. If
both arrive together, the first check succeeds. The game stores the
cursor row at `$11080` and returns at `$11082`. It never reaches
the cancel test at `$11084` on that visit. The [panel code](../src/game/layout.cpp)
keeps this order. Other panels have their own checks.

**ROM run, both US releases.** A directed test supplied both new
presses together at `$11060` with and without an inner question.
The game saved the selected row and left both levels unchanged.
With cancel alone it backed up just the inner question if present,
otherwise the outer choice.

**Unknown.** The [nested panel test](../tests/frame/layout.h) uses
separate presses. It does not establish how often both arrive together
in ordinary play.

## Full-width drawing still waits for another update

**ROM static, both US releases.** A full-width request skips the gradual
growth of the window. At `$941E` the game sets up a single drawing
pass. After saving the background, the test at `$9470` takes the
return at `$9478`. The next call finds the pending pass and starts
drawing at `$947A`. Combining the capture and draw would show the
window one update early.

**ROM run.** The [window limit test](../tests/frame/window.h) forced
this flag at the last index. The first call saved 99 entries and
left one pass pending. The next call drew the full window, wrapped
the index and reset the background pointer. The ordinary expanding
version in the overlap test started drawing on its first aligned call.

## A request can leave the list without producing text

**ROM static, both US releases.** The message reader at `$110EE` waits
while the previous message is busy. When the first request is nonzero,
it moves the list forward at `$110FC`. Only then does it check the second
part of the request. If that part is zero, `$1112C` returns without
starting a message. The next request stays at the front of the list.

**ROM run.** The [queue test](../tests/frame/text.h) supplied a request
with just the first part set. It left the list and the busy flag stayed
clear. This is a forced input. Whether normal play produces such a
request is unknown.

## Pause can return with its flag set

**ROM static, both US releases.** Start enters the pause loop at
`$5E1A`. A held B at `$5E3E` or a newly pressed C at `$5E46` can take
the early return at `$5E68`. Both leave the flag at `$FFF63A` set.
The next call can go straight back to the paused path. The normal
Start exit clears the flag at `$5E5C`.

**ROM run.** The [controller test](../tests/frame/interrupt.h)
exercises those three buttons on entry and while already paused.
These cases establish the flag and return path. They do not establish
what a player can accomplish in every surrounding game mode.

## Two good checksums can preserve different parties

**ROM static, both US releases.** The check at `$D23A` and `$D246`
tests each occupied copy against its own sum. Two passes leave both
copies intact. This can happen if a reset lands between the first
return at `$D674` and the second trip through `$D618`.

**ROM run.** The [disk test](../tests/cross_release.cpp) resets at
`$D614` and saves to the next slot after restarting. The second slot
changes in cartridge memory. The earlier pair still disagrees, so
the file on disk remains at the last complete image. The
[save chapter](how-it-works/saves.md) explains the warning at exit.

## Empty slots can escape repair

**ROM run, both US releases.** With matching signatures and both
occupied marks clear, the test at `$D22A` can skip a damaged record.
The [empty-slot cases](../tests/frame/menu.h) damage one copy of each
pair in turn. The original reaches `$D252` without checking the sum
at `$D676`. The cartridge logic keeps that behavior. The
[Windows recovery tests](../tests/save_store.cpp) check the suspect
file separately, with and without a good backup.

## One visible effect counts down twice

**ROM static, both US releases.** The object at `$59FA` first waits
out a hidden phase. Once visible, it reduces the same timer at `$5A54`
and again at `$5A82`. A negative result at the first check requests
removal. A negative result at the second check sets a different field.

**ROM run.** The [directed object test](../tests/frame/opening.h)
follows 48 passes starting at 95. The last leaves the timer at minus
one. The next pass requests removal. This test supplies the object
directly. The [arrival test](../tests/frame/map_events.h) also ran
the two producers at `$803E` and `$8050` on both releases. Starting
with the event already selected, the two objects went through the
same delay and countdown and left the list on update 76. The test
does not establish which earlier story choices reach that arrival.

## Swapping equipment can target read-only memory

**ROM static, US/Europe Rev A.** When the old piece is on the first
inventory page, the game can try to clear its on-screen mark using a
list address that is still zero. At `$ACFA` it writes a byte at that
address plus the row offset. The write then goes to the read-only part
of the cartridge. The equipment and its mark in working memory have
already changed.

**Reference emulator.** A 4,876-frame test starts from the private
Paseo reload, changes Amy's armor, visits the counter, declines saving
and replaces the armor directly. BlastEm and Genesis Plus GX both
reported one byte write from `$ACFA` to `$5B` on frame 4,577 (starting at
zero). Both continued. BlastEm's memory and the second emulator's
picture showed the replacement equipped and defense at 92. Both ended
back in town with all 8,192 save bytes unchanged.

**ROM run, both US releases.** The [three-machine replay](../tests/frame/exchange.py)
uses the [same button sequence](../tests/equipment.h) from power-on.
The control and conversion agree on one byte write at `$ACFA`, to
`$5B`, on zero-based frame 4,577 at half tick 8,203,226,080. The
old armor loses its mark, the replacement gains it and defense goes
from 88 to 92. The three private save copies remain unchanged through
all 4,876 frames.

**Inference.** A plain ROM has no writable storage at that address.
[The bus](../src/console/machine.cpp) keeps the access time and the
value driven on the bus. It leaves the ROM alone. The player reports
the first such access once per session. No special case for Amy or
this instruction is needed. The [regression test](../tests/equipment.cpp)
also checks the distinction between read-only program space, unsupported
addresses and the separate save area. This observation concerns the
tested cartridge and operation. It does not establish a physical
console's exact clock phase.

## Two draws can leave the result of one

**ROM run.** An interrupt between the seed read at `$6B98` and the write
at `$6BB8` can reuse the same starting value. The [forced cases](../tests/forced.cpp)
show both complete writes. The second one can overwrite the first with
the same number. The conversion preserves the order and timing.

## An extra experience point even after exact division

**ROM run.** The [paired probes](../tests/gameplay.cpp) exercise the division
at `$F2C2` and the addition at `$F2CA`. Twelve points divided among three
survivors give five apiece. A zero pool gives one. With a synthetic pool of
65,536 and one survivor, the quotient cannot fit. The processor leaves the
original pool in place, the game keeps its low 16 bits and the share becomes
one. These large inputs test arithmetic. Their occurrence in play is unknown.

**ROM run.** The victory payment at `$F312` can wrap a 32-bit balance
on synthetic inputs. A balance of 200 plus 4,294,967,294 becomes 198.
Only an enabled money multiplier applies the [display limits](how-it-works/rewards.md).

## A division by zero restarts the game

**ROM static, both US releases.** Three divisions in a fight take their
divisor from the game's records. The hit check at `$276A` divides by the
target's agility. The two damage formulas at `$27F4` and `$2AC8` divide
by five times the target's defense plus 100, kept to 16 bits. None of
them tests for zero. A zero divisor makes the processor raise its
division exception. Like every other exception, it leads to `$0200`,
three empty instructions before the startup code at `$0206`. The game
starts over without a console reset. The exception frame and the old
return addresses remain in memory, as after the
[save desk restart](#the-save-desk-can-restart-with-old-returns-still-on-the-stack).

Every enemy loads an agility from 10 to 198. A member's agility can
fall to zero when a lowered value expires at `$1CE4`. Whether such a
member can ever be the target at `$276A` has not been established.

**ROM run, both releases.** The [frame comparison](../tests/frame/fixture.h)
forced a zero divisor at all three instructions. The original and the
conversion both stacked the status and the next address and continued
at `$0200`. These are forced states. No recorded play reached them.

## A cancelled swing still switches hands

**ROM run, both US releases.** The [weapon checks](../tests/gameplay.cpp)
put item 92 in either hand. The right hand can use it. The left hand
rejects it at `$1D9A` because it belongs to type 3. By then the member
has stopped defending and the hand counter has already changed at
`$1D78` and `$1D7A`. The game keeps that change. The cancelled attack
uses no target or hit draw and gives the right hand no extra swing.

## An unusually high hit limit can send two different signals

**ROM run, both US releases, constructed inputs.** At `$279C` the game
subtracts the draw from the limit to compare them. With a draw of 41,
both 32,808 and 32,809 pass this comparison and leave the miss marker
clear. The second difference is 32,768, which sets the sign bit. The
caller at `$20E2` checks that sign and skips the damage in the second
case. The other thirteen callers of `$27AA` and `$27C8` check the same
sign. These limits were supplied directly to test the processor flags.
There is no evidence of such high limits in ordinary play.

## An oversized technique result leaves the product in place

**ROM run, both US releases.** The [directed checks](../tests/gameplay.cpp)
supply unusually large powers. At 115 percent, power 56,987 deals
65,535 damage. Raising that power to 56,988 gives a product of 6,553,620.
Dividing by 100 would give 65,536, one too many for the processor's
16-bit result. The division at `$2846` leaves the product in place.
The life subtraction at `$2810` takes its low 16 bits, just 20 damage.
The same thing happens at `$285C` with 107 percent and power 61,249,
for 43 damage. These are constructed cases. Ordinary play has not
been shown to reach those powers.

## An enemy heal can count more than the life restored

**ROM run, both US releases.** In a constructed battle the heal at
`$2F1A` raised 99 life to 100 when the maximum was 100. It marked
the original amount of 20 as a recovery at `$2F34`. The call at
`$2F38` added that marked 20 to the [group total](how-it-works/battles.md#repeated-strikes-and-the-two-totals)
even though only one point of life was restored. The same amount
was added when life was already full.

## Luck rarely matters against enemy techniques

**ROM static, both US releases.** Before most enemy techniques, the
game asks whether the target resists. At `$2C2E` it reads the target's
luck into the lower half of a processor register and divides by 50 to
choose a row of odds. The upper half still holds part of the previous
random seed. When that part is 50 or more, which is almost always, the
division cannot fit its result and leaves the register unchanged. Any
luck of three or more then falls in the last row. Only a luck of zero,
one or two chooses another row. The conversion keeps the stale half.

## Two enemy techniques lower the same value

**ROM static, both US releases.** The enemy techniques at `$307E` and
`$30A4` queue different messages, `$121E` and `$121F`. Both then take 20
from the member's defense, the value the damage formulas divide by.
Neither changes agility.

## A large blow can lose its high part

**ROM static, both US releases.** The last step of each damage formula
divides by 256 with a shift that keeps only 16 bits (`$280E`, `$2AD0`).
A product of 65,536 or more wraps first, so a very strong blow can take
less life than a weaker one. In the hit check, the attacker's dexterity
times 256 is also kept to 16 bits at `$2768`. Whether play reaches these
values is unknown.

## Stopping a track removes a return address

**ROM run, both US releases.** The command at `$BA1C6` makes the same
write as the one at `$BA1CE` and continues into it, making the write twice.
Both paths can restore an instrument before `$BA1FA` removes the inner
return address. Only then does `$BA1FC` use the next one. The
[paired tests](../tests/music.cpp) keep both stack reads separate even
when a frame ends between them. An ordinary return would read an extra
byte from the score.

## A pitch comparison beyond the masked range

**ROM static.** At `$B9AE6` the game keeps ten bits of the new pitch for
comparison. The largest possible value is 1,023. At `$B9AEA` it compares
that result with 1,233. The unsigned branch at `$B9AEE` therefore skips
the addition at `$B9AF2` on this path. The [track code](../src/game/tracks.cpp)
keeps the mask, comparison and elapsed time. The isolated test can start
directly at the branch with either set of flags.

## Checking the FM chip without waiting

**ROM static and ROM run.** When selecting a register on the second FM
bank, `$BA9CE` and `$BAA60` test a busy bit but proceed without branching
on that test. The game still waits before writing the data. The first
bank has a wait before selecting its register as well. The
[instrument and bank tests](../tests/music_systems.h) preserve the
different sequences. The [sound chapter](how-it-works/music-and-effects.md)
explains why these reads take time.

## A drum can read past the upload

**ROM static.** The loader at `$5DB8` copies 6,830 bytes. One of the eight
setups in the program uploaded from `$BDC2A` starts 18 bytes before the
end of that copy and requests 513 bytes. It stays inside the 8 KiB of
sound RAM. The final 495 bytes come from memory outside the upload.

**ROM run, both releases.** The [forced selection](../tests/drum_original.cpp)
read all 495 bytes. Changing their initial contents or writing to them
before a warm reset changed the values sent to the chip. The player
keeps the live reads. It neither truncates the hit nor adds silence.
The [two cold starts](../tests/drum_observer.py) included reads of the
command byte before the main game wrote it. That byte is farther up in RAM.

**ROM run, Rev A.** The [21 short routes](development.md#final-verification)
contained 4,709 main-processor writes to `$1FFF`. One wrote zero.
None selected the longer range. The [observation files](../tests/reference_dump.h)
retain every sound read past the upload. Across the 88,600 frames there
were no sample reads from `$1AAE` through `$1C9C`. Neither 1,800-frame
cold start reached that range either.

**Unknown.** The forced test does not establish where the game might play
that full hit or how uninitialized memory would sound on a particular
physical console.
