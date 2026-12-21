# Frames and late frames

Hold a direction in town. The console keeps drawing pictures while the
game works out whether the party can move. The game has to ask the
controller which buttons are down. It can go several pictures without
asking.

## Three different counts

**Reference emulator.** On the measured new-game route, both emulators
showed the first controlled step beginning on frame 3,850. The character
moved one pixel to the left on that frame and arrived at the next tile
on frame 3,865. Counting both ends gives 16 pictures for a 16-pixel step.
That describes this walk. It does not give every action a fixed duration.

**Hardware documentation.** A Genesis draws the screen a line at a time.
There is a short period between pictures when the display is blank. At
that point the video chip can ask the main processor to interrupt what
it is doing. The processor can postpone that request. It can also be in
the middle of a previous interruption.

**ROM static.** When the game responds, the processor has already saved
the address of the next instruction and the old status on its stack.
The game's interrupt routine starts at $5A90. Its first instruction saves
60 more bytes. To see where the processor left off, look at the stack
before that instruction.

Keep three separate counts.

1. **Video frames** count the pictures, including those during loading.
2. **Handler entries** count how many times the processor reaches $5A90.
   A picture can pass without an entry.
3. **Zero-selector entries** count visits where the byte at $FFF62A is
   zero. The game has reached the handler but has no queued update to
   perform there.

**Reference emulator.** On the 3,900-frame route through the first step,
each emulator recorded 3,785 entries. There were 115 frames without an
entry. On another 250 occasions the handler ran and found a zero. Adding
those numbers together and calling the sum “late frames” would give a
misleading answer.

## A button that the game never sees

**ROM static.** A nonzero byte tells the handler what job to do. The
normal job includes checking the controllers and transferring colors
and sprite information to the display. Pause has a different job.
When the byte is zero, the handler skips those queued tasks. It still
services [music and sound effects](music-and-effects.md), advances the
random sequence and clears the byte.

**Reference emulator.** In the short test the game read the controller
on frame 445, skipped frames 446 through 465 and read it again on 466.
A press of B that started on 446 and ended on 447 left no trace in the
game's buttons. Holding it instead made the game see it on 466. Starting
the press on 445 made it visible immediately. Both emulators showed this
difference at the controller port and in the game's own button state.

The [local controller check](../development.md#local-recording-checks)
also missed the brief press. A held B became visible on 467. On 466 the
main program was still working when the interrupt arrived. It asked for
the next controller check only after that interrupt returned. This leaves
a one-picture difference from both references. Which picture a physical
console would use is **Unknown**.

**Inference.** A player can miss a short press even when the emulator
draws every picture. A faithful replay must give the machine the physical
press and release and let the game decide when to look.

## What happens while the game waits

**ROM static.** At `$6B8C` the main program lets the vertical interrupt
through. It checks the request byte at `$6B90`. At `$6B94` it decides
whether to go round again. The decision uses the result it just read.
If the interrupt arrives between the two, the handler can clear the
request and still leave the main program one more trip around the loop.

**ROM run.** The [wait test](../../tests/frame/directed.cpp) tries both
interrupt positions. Each time the processor saves the status and return
address in six bytes. The handler then saves fifteen registers. After the
[screen work](display.md), sound and the [draw](random-draws.md), it
restores those registers. At `$5B1A` the processor restores both the
status and address. The earlier decision survives. A second request
during sound service can keep the foreground waiting longer.

## What Start changes

**ROM static.** The controller shares some wires between buttons. At
`$5C90` the game reads each port twice, changing the selection wire in
between. It remembers both the buttons held now and the buttons newly
down since the previous check. A held Start can therefore pause the game
without immediately resuming it.

At `$5E1A`, a new Start press requests a sound and sets a pause flag.
The game keeps asking for controller checks while the main action waits.
Another new Start press requests the other sound and clears the flag.
Two [early exits](../original-quirks.md#pause-can-return-with-its-flag-set)
leave it set.

**ROM run.** The [controller checks](../../tests/frame/interrupt.h)
compare all 256 button combinations, first pressed and then held. They
also cover six pause paths. This establishes the console-side response.
The delay through a keyboard, gamepad and screen depends on the device.

## When is a frame late?

**ROM static.** The main program sometimes queues work and waits for
the handler to clear it. Two addresses in this wait are $6B90 and $6B94.
The program also loads screens, changes modes and temporarily blocks
interrupts. A zero by itself cannot tell us which of these was happening.

**Reference emulator.** The very first interrupt in the short test saved
$6B94 in BlastEm and $6B90 in Genesis Plus GX. Both were in the wait.
Their totals agreed, but the two processors had reached different places
in that loop.

To call an update late, we need to see unfinished game logic when the
update was due, the game returning to that work and the later write that
finally queues it. The [measurement tables](../development.md#comparing-the-three-machines)
keep the raw counts and the limits of that evidence separate.

**Reference emulator and ROM static.** In the first battle, each tool
showed two clear cases during the fight. On frame 6,837 the processor
was still working through the list of objects. On 8,684 it was still
preparing the small images that make up the moving characters. Both
times it returned to the interrupted work before asking for the next
update at $874C. The screen effect on the way into battle accounts
for another 64 visits with work still in progress. Keep those separate
from the two during combat.

One difference in the totals arose before the fight. On frame 5,002,
after the passage between maps, one emulator had finished loading in
time to queue work. The other reached the same write a little later.
That one difference gave BlastEm 604 zero entries over the route and
Genesis Plus GX 603. It is still unknown which timing an original
console would produce.

## Why a few cycles can change a battle

**ROM static.** The calculation at $6B98 starts by reading a number
from $FFF636, called the seed. It works out the next number and stores
it at $6BB8. Game logic uses this calculation, and so does the interrupt
handler, even on a zero-selector entry.

**Inference.** Imagine the main program has read the seed but has yet
to store its answer. An interrupt now takes over. Its calculation can
read the same old seed, finish and store its answer. The main program
resumes with its original calculation still in progress and writes its
own answer over the handler's. Two calls can therefore share a starting
point. If the first calculation had finished just before the interrupt,
the handler would have used the new seed instead.

A comparison of the final number alone can miss an intervening write.
The timing of an earlier sound operation can change which instruction is
interrupted. This is why the project keeps the order and time of the
writes, including the two halves of a 32-bit store on the 68000 bus.

**Unknown.** These reference runs cannot determine the exact behavior
of every original console or every later battle. A route with no observed
interruption inside the calculation cannot rule one out elsewhere.

**Reference emulator.** None of the five routes caught a calculation
in that interval on either tool. The starting seeds did differ later in
the battle recording. An interruption inside the calculation is therefore
not needed to explain why two playbacks can diverge.

## Loading a town again

**ROM run.** Loading a midgame save in Paseo and a later save in Aukba
illustrated a different way to change a draw. In both cases the town
update was still unfinished when the next video request arrived. In
Paseo a group of four draws happened after the interrupt. In Aukba the
group had ten draws. The game read the same save and took the same first
step as in both reference emulators.

**Reference emulator.** Each reference had time to prepare the update
before the request. The group of draws started one frame earlier. Their
order relative to the interrupt changed which number was available when
the game entered the handler. The next starting numbers briefly agreed
again. A single later match would have hidden the earlier difference.

**Inference.** Independent chip tests support the memory waits used by
the [virtual console](virtual-mega-drive.md) for the observed accesses.
Testing a different delay in an isolated experiment moved the work across
the deadline. The play code keeps its original wait rules. The precise
startup timing of a physical console remains unknown.
