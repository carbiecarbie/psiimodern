# Where a random number comes from

**ROM static.** Imagine writing a number on a slip of paper. Whenever the game
needs a surprise it reads the number, does some arithmetic and writes a new
number on the same slip. The number is called the *seed*. Two copies of the
game with the same seed will agree on the next draw.

At `$6B98` the game reads the seed from `$FFF636`. A zero seed gets a fixed
starting value from the cartridge. Multiply by 41 and keep the lowest 32
bits. Split that product into two equal halves. Add the halves together
and keep the lowest 16 bits of the sum.

- The new seed has that sum in its top half and the low half of the product
  underneath.
- The number returned to the caller has the high half of the starting
  value on top and the sum underneath. Different callers use different
  parts of it.

For example, starting at 1 gives a product of 41 and a sum of 41. The
caller gets 41. The next seed is 41 times 65,536 plus 41, or 2,687,017.

## Why a tiny delay can change a battle

**ROM run.** The display interrupts the game about sixty times a second.
Its handler also draws a number at `$5B0C`. If that happens between the
first read and the write at `$6BB8`, two draws can start with the same
number. Both write back a result. Looking only at the final seed can make
two draws look like one.

**ROM static.** At `$5B06` the game calls the sound driver. Only after it
returns does the handler reach the draw at `$5B0C`. Even if the screen
has no new work queued, both calls still happen. The handler restores
the interrupted calculation's registers before the main game continues.

**ROM run.** The [interruption test](../../tests/forced.cpp) arranges this on purpose.
It compares the two halves of each write, the saved return address, the
registers and the exact time. A reset between the two writes cancels the
remaining work. A picture can finish partway through a write. The next
safe place to resume a saved test state is an instruction boundary.

The test uses two starting seeds. It puts the interrupt before, inside
and after the foreground draw. With the interrupt inside, the second
write repeats the result of the first. With the interrupt outside, the
second calculation has the new seed. The same code can therefore make
two calls and advance by either one or two draws.

See [frames and late updates](frames-and-late-frames.md) and
[how a walk becomes a battle](encounters.md).
