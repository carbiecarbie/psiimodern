# What happens in a fight

A fight looks like a simple exchange of blows, but the game makes many
small decisions along the way. Who goes first? Does a swing land? Why
does an enemy pick on one member more than another? And how does the
game put everything back when the fight is over?

## Setting the stage

**ROM static, both US releases.** The [encounter](encounters.md) leaves
a formation number at `$CB00` and switches the game to mode 20. At
`$84CC` the game blanks the screen, remembers where the party stood on
the map, loads the battle scenery and clears its working memory. It
copies every member's record to `$C900`, so that changes made during
the fight can be undone afterwards.

At `$0796` the game builds the picture from nothing. Each active member
gets a picture at one of four fixed places, chosen by position in the
party. The formation selects up to two kinds of enemy, how many of each
and a set of places in one row. Every enemy of a kind is identical. The
game copies the same experience, money, attack, defense, speed, life
and techniques from the kind's description into each enemy's record.
No random draw happens while the picture is built.

Each kind also brings an escape chance. The fight keeps the lower of
the two at `$CB18`. A chance of zero means no escape and no technique
that changes an enemy's condition.

At `$8624` one random draw decides whether the enemies get a free first
round. It happens in one fight out of eight, but never in formation
`$103`. Then the music starts and the scene fades in.

## Choosing what to do

**ROM static, both releases.** Each update, the battle loop moves the
pictures and calls the turn routine at `$EADA`. While a window, a
message or an action is still on screen, the turn routine waits. In
the menus the player can start the round or give a member a new
command: attack, technique, item or defense, with a target when one is
needed. Each choice goes into a 16-byte record per member at `$CC10`.
The game keeps these records between rounds, so the same commands
repeat until the player changes them.

The small blinking cursors that mark the current choice are objects
too (`$180A`, `$1882`, `$1964`). They change every eight updates, and
only the cursor of the newest window responds to the controller.

## Who moves first

**ROM static, both releases.** Starting the round builds the turn order
at `$F004`. Every able member gets a speed equal to agility plus a
random number from 0 to 15. A member who attacks gets two places, one
for each hand. Each enemy gets one place by the same rule. The places
are sorted from fastest to slowest. Then, one at a time, each fighter is
told to act, and the turn routine waits until that action is over.

After every action the game checks both sides. When nobody in the
party can act, the fight is lost. When no enemy remains, it is won. At
the end of a round the next one starts on its own, unless the player
pressed a button to return to the menus.

## Faster battles and fewer flashes

**ROM static, both releases.** The [entrance](../../src/game/combat.cpp)
at `$86D8` builds the enemy pictures in 64 passes. Each pass reveals only
part of each tile. During an attack, `$332E` sets a hit counter to 48.
The victim counts down through zero. The game can keep working on
other effects at the same time.

In live play, [game speed](music-and-effects.md#when-the-game-runs-faster)
shortens the time between updates. The reveal and hit still take their
original number of updates. The older battle options below are retained
for recorded inputs.

**Earlier PSIIModern options.** Entry only fills each tile in one visit. Fast
also starts the hit counter at 24. Think of a round with several hits.
The earlier ones can finish sooner, but you still need time to react to
the last one. The [battle code](../../src/game/battle_pace.h) reserves
24 updates once at the end of a round with shortened hits. During that
interval the game still reads buttons. It remembers a fresh press to
change orders. Start still pauses play. The next round begins on its own
if you leave the controls alone.

A shorter fight can change the result of a roll because a [random draw](random-draws.md)
also happens on each vertical interrupt. The rules for attack, defense
and rewards remain the same.

**ROM static, both releases.** In formation `$103` the color routine at
`$6812` checks whether the background is red. Changing that color in the
game's working copy can change the work it does next.

**PSIIModern option.** Reduce flashes replaces repeated red flashes with
one soft cue when the display receives the colors. The game gets its
original colors back before play resumes. A struck enemy stays visible
behind the impact animation, even on updates where the game normally
leaves its picture out.

## A member's turn

**ROM static, both releases.** When a member's place comes up (`$1C1C`),
the game first looks at the member's condition. A member who cannot
move only counts the condition down. Some conditions have their own
effect instead of the command, such as a value lowered by 40 or
techniques blocked. Otherwise the game reads the stored command at
`$1D34`.

**ROM run, both releases.** At `$1D34` the game saves the full command
and uses its two lowest bits to choose attack, technique, item or
defense. An [attack](../../src/game/fighters.cpp) ends the member's
defense and switches hands. The right hand is used when the new
counter is one, the left when it is zero. An empty hand or a type 3
item in the left hand [still uses that turn](../original-quirks.md#a-cancelled-swing-still-switches-hands).

The [weapon checks](../../tests/gameplay.cpp) cover three ranges.
Range zero picks one living enemy. Range one visits positions four
through zero in that order, skipping the fallen and the other group.
Each eligible enemy gets its own hit roll. Only hits use a damage
draw. A higher range uses the same animation as the group attack
but picks just one target. Some special weapons use a fixed power,
strike several times or try to stop an enemy.

**ROM static, both releases.** A technique (`$1F70`) needs enough
points. Its record gives the cost,
the kinds of enemy it affects and its power. The effects include harm
to one enemy, a group or all of them, healing, revival, a raised value
for one member or the whole party, and condition changes. The points
are spent after the effect (`$251C`). An item (`$2570`) works in a
fight only when its record allows it. The game then picks a technique
for it, so a healing item behaves like a healing technique that costs
no points. Defense (`$2694`) marks the member until the next attack.

## Choosing a target

**ROM run, both releases.** The [directed checks](../../tests/gameplay.cpp)
follow the [selection steps](../../src/game/strikes.cpp). At `$26EC`
the game finds the chosen party member and their picture. Only a living
member gets the target mark.

For an enemy, the game first checks the requested group (`$2736`).
It stores the number left minus one, so zero means one survivor. A
negative count switches the choice to the other group. The game writes
the first group's kind for messages and replaces it if it chose the
second group.

The search at `$270C` draws a position from zero through seven. With a
starting seed of one, the first three choices are 1, 2 and 4. In the
test, position 1 has no life left and position 2 belongs to the wrong
group. The game keeps the group and draws again until position 4 fits.

## Repeated strikes and the two totals

**ROM run, both releases.** Between strikes, the game checks the first
five positions in order (`$2862`). It stops at the first living enemy of
the chosen group, without drawing a number. This check preserves the
previous target. If a strike remains and there is still someone to hit,
the weapon goes back to choosing a target at `$1EEC`. In the
[directed tests](../../tests/gameplay.cpp), a survivor in the fifth
position counts. A survivor in the sixth alone ends the attack.

Each group has its own running total at `$CB20` or `$CB22`. The game
adds the amount at `$288E` and keeps the low 16 bits. A recovery carries
a marker in bit 14. An enemy close to full life can recover less than
the [amount added to the total](../original-quirks.md#an-enemy-heal-can-count-more-than-the-life-restored).

## Does the blow land, and how hard

**ROM static, both releases.** At `$2762` the game compares the attacker's
dexterity with the target's agility. It multiplies dexterity by 256,
keeps the low 16 bits and divides by agility. This sets the highest
random number that still hits. The draw ranges from 0 to 255.

| Dexterity against a target with 20 agility | Highest successful draw | Successful draws out of 256 |
| --- | ---: | ---: |
| 9 | 204 | 205 |
| 10 through 29 | 229 | 230 |
| 30 | 255 | 256 |

The two thresholds are half the target's agility and one and a half
times its agility. A status condition halves the limit, rounding down.
At 9 dexterity in this example, a roll of 102 still hits with that
penalty. A roll of 103 misses. A refused technique reaches the same
decision at `$2790` with a special limit of zero and skips the draw.

**ROM run, both releases.** The [technique checks](../../tests/gameplay.cpp)
start at `$27AA`. In a fight with no chance of escape, power 500 is
refused even against a matching target. Powers 499 and 501 still reach
the type check. The technique and the target must share at least one
type. A refusal queues a message and clears the limit.

Some effects enter directly at `$27C8` and skip those restrictions.
Both paths check the caster's status. With bit 3 set, a limit of 83
falls to 41 and a roll of 41 still succeeds. A limit of 81 falls to 40
and the same roll misses. A limit of one falls to zero. That last case
skips the draw just like a refusal, but leaves the message alone.

A blow that lands (`$27D4`) adds a random number from 0 to 31, 84 and
the attacker's strength. The game multiplies that by 256 and divides
it by five times the target's defense plus 100. The weapon's power,
plus two, multiplies the result, and a division by 256 brings it back
down. That much life is taken from the target. A technique multiplies
its own power by a random factor from 84 to 115 percent (`$2836`).
The steadier formula (`$284C`), used by special weapon attacks at
`$1EC6` and `$1F1A`, ranges from 92 to 107 percent. Each formula uses
one draw and drops any fraction of a life point.

Three of these divisions take their divisor from the game's records.
A divisor of zero would stop the processor with an
[exception](../original-quirks.md#a-division-by-zero-restarts-the-game).

When an enemy's life reaches zero, its experience and money join the
pools that the [victory](rewards.md) later shares out.

**ROM run, both releases.** The [directed checks](../../tests/gameplay.cpp)
give a target one, two or three life points before a two-point blow.
The first two cases set life to zero and credit both pools. The last
leaves one point and pays nothing. The two technique formulas share
this [damage step](../../src/game/strikes.cpp) at `$2810`.

At power 100 the damage tells you the percentage directly. With a draw
of 41, the [wider range](../../src/game/strike_rules.h) starts at 84.
Counting around its 32 possible values leaves 9 extra points, for 93.
The steadier range starts at 92 and has 16 possible values. The same
draw adds 9 there too, for 101. The checks cover every percentage in
both ranges, including the lowest and highest.

Here is how the [physical damage formula](../../src/game/strike_rules.h)
gets those two points. The draw contributes 9. Add 84 and an attack of
40 to get 133. Scaling by 256 gives 34,048. With zero defense the
divisor is 100, so 340 remains after dropping the fraction. With
weapon power zero the multiplier is two. The game divides 680 by 256
and drops the fraction again, leaving two points of damage.

With all the numbers in hand we can work that out at once. During
play the game reads each number in turn. An update can interrupt the
calculation, so the game keeps the partial result and picks up where
it left off. It can even resume after a roll without rolling again.

## The enemies' turn

**ROM static, both releases.** Enemies act at `$2A3A`. A stopped enemy
only counts down. Otherwise the enemy may use a technique, by a chance
taken from its record (`$2A7C`). An ordinary attack picks a member from
a short list at `$2B20`, where the first two places in the party are
three times as likely as the third or fourth. The blow at `$2AA8` adds
a random number from 0 to 63, 68 and the enemy's attack, divides as
above by the target's defense, then multiplies by the enemy's attack
again and divides by 256.

An enemy technique has a code (`$2C8E`). Some codes simply hurt one
member or all of them. Others stop, poison or put a member to sleep,
drain life, heal an ally, split the enemy into a free place, empty
technique points or lower strength or defense. Most of them first ask
whether the target resists (`$2C28`). The target's luck chooses a row of
odds, but a stale part of a processor register makes almost every luck
of three or more fall in the
[same row](../original-quirks.md#luck-rarely-matters-against-enemy-techniques).

## Escape, defeat and victory

**ROM static, both releases.** Escape (`$F460`) draws a number from 0 to
255 and succeeds when it does not exceed the escape chance at `$CB18`.
A failure gives the enemies a free round.

A defeat sets mode 0, which shows the defeat screen at `$87AC`. It
redraws the battle graphics without one color, shows a message and
waits up to 1,800 updates before the game returns to mode selection. A
defeat on the map reaches the same screen through `$7DF2`.

After a victory the game pays [experience and money](rewards.md). Every
way out of a fight passes through `$F4BE`. There the game clears the
temporary conditions and copies the saved values back from `$C900`, so
raised or lowered values last only for that fight.

## Growing stronger

**ROM static, both releases.** After the fight, `$F328` checks one of the
eight characters on each update, including those not in the party. When
experience reaches the next row of that character's table, the level
rises. Nine values grow by the table amount times a random factor
between one half and one and a half (`$F430`). Maximum life and
technique points rise, but the current values stay. New techniques can
appear. The same character is checked again, so several levels can
follow one victory. Level 50 is the last. After the eighth character,
mode 12 returns the party to the map.

## How the conversion was checked

**ROM run, both releases.** Every instruction of the battle code was
compared with the original processor one step at a time. The check
started from chosen states, followed every branch both ways and every
slot of the battle's selection tables, and sent an interrupt at each
half tick inside each instruction.

**ROM run, Rev A.** Recorded play then ran the converted program
beside the original: the fights on the suite's short
routes, the [two later battles](../../tests/later.py) and six longer
stretches with boss fights, escapes, special attacks and the whole
ending. Each instruction's result, every picture and the sound had to
match. The
[development guide](../development.md#frame-verification) lists the
counts. These runs establish the cases they cover, not every possible
fight.
