# How a walk becomes a battle

**ROM static.** The map checks for danger at `$116BA`. Standing still, a
busy window or an unfinished step can end the check immediately. On foot
the game looks for the middle of a tile. A vehicle on the ordinary world
uses the tile edge instead. Once the party reaches the right position, the
game consumes the movement signal at `$11716`.

A counter at `$FFCB0C` measures the accumulated risk. A step does not
always have the same cost.

| Where | Increase for a qualifying step |
| --- | --- |
| Ordinary world | One, plus one on foot and two without reduced risk |
| Area 3 | Two, plus two without reduced risk |
| Other maps | Two when the selected local group is present. No draw if the group is zero. |

The two world paths use the party's location to find a group in the
cartridge. On local maps the game chooses between two group fields.

## A chance on each step

**ROM run.** At `$117C6` only the lowest eight bits of the counter survive.
An increase from 254 by two wraps to zero. The game divides the resulting
counter by eight, rounding down. A counter of 73 gives 9. A draw from 0
through 8 starts a battle. A draw of 9 misses. On a hit the game clears
the counter and uses three bits from the other half of the [same draw](random-draws.md)
to pick one of eight formations. The [directed cases](../../tests/gameplay.cpp)
exercise the boundaries, movement guards and three exits on both releases.

F2 changes only that last comparison. In the
example above, half accepts four values, double accepts eighteen and off
accepts none. The 25% setting accepts two. Dividing nine by four leaves a
remainder, which the game drops. If the original threshold is below four,
no draw can win that check at 25%. The game still updates the counter and draws. Each choice
takes effect on the next eligible check. No setting promises a particular
number of steps.

## When the story calls for a fight

**ROM static.** During [exploration](exploration.md#who-gets-the-next-turn)
an event gets a turn at `$7D9C` before the danger check at `$7DA0`.
One event at `$81E6` waits until the windows are clear and checks four
pairs of flags. If they all match, `$8212` supplies the formation and
selects battle mode directly.

**ROM run, both US releases.** In the [event cases](../../tests/frame/map_events.h)
each missing pair prevented the fight. With all four present and no
step pending, the fight started without a random draw. With random
encounters off, the same formation reached the start of combat even
when a step also called for a draw. In that case the game still spent
the step and drew the same number. See what happened when the test
forced [both requests together](../original-quirks.md#a-step-can-still-be-checked-after-a-scripted-fight-is-requested)
with ordinary encounters enabled.
