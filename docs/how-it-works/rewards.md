# What a victory pays

**ROM static.** When the party wins, the game sets a short countdown at
`$F158`. During that wait it can enter the experience routine at `$F270`
many times. Only one pass awards points. A call at `$F284` finds a living
party member. The routine then counts everyone with life remaining, divides
the experience pool by that count and adds one to the whole-number result.

**ROM run.** With twelve points and three survivors, each gets five. A
fourth member with no life gets nothing. A pool of zero still gives one.
With nobody alive the calculation skips the division. Each recipient
normally stops at 9,999,999. The message gives the share offered to each
survivor. Someone already one point below the limit can only use one.

The money routine at `$F308` pays the party once. It adds the amount to the
existing balance and passes control to `$F4BE`, which
[ends the fight](battles.md#escape-defeat-and-victory). Then the game
checks [who gained levels](battles.md#growing-stronger). The [directed tests](../../tests/gameplay.cpp)
also follow an escape and a defeat, which bypass both awards.

## Changing the rewards

F3 multiplies each share after the extra point.
F4 multiplies the money earned in that battle. Savings already in the
account stay separate. The game remembers both settings at the phase change
that starts the victory countdown (`$F154`), before the first wait. A change between the two messages affects the next
victory. F5 restores normal play and keeps progress already earned.

**ROM static and ROM run.** The battle message can show six digits
(`$111F6`). The balance window can show eight (`$113A6`). With the money
multiplier enabled, the player fits the award to both displays and reports
what it added. At 99,999,997 there is room for two. A larger existing
balance is left alone. At 1× the game's own arithmetic applies, including
its [unusual overflow cases](../original-quirks.md).

The [two later battles](../../tests/later.py) use saved parties. In one,
the ordinary share was 379 and the party earned 320 mesetas. At 4× and
2× the game displayed 1,516 and 640. In the other, 2,239 and 1,092 became
8,956 and 2,184. The checks read the digits the game prepared, compare
the actual gains and keep pictures of both messages.
