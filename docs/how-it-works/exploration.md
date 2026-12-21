# How the party walks through a map

Walk beneath a pipe in a dungeon. Your character disappears behind it,
takes another step and comes out on the other side. How can the game
draw a solid pipe across a path and still let you through?

It keeps separate answers to two questions. Which picture should cover
this spot on the screen? Can the character stand here? The answers can
change independently.

**ROM static** describes a rule read from the two US cartridges. A
number beginning with `$` points to a place in the program or in the
console's memory. **ROM run** describes what happened on the
[virtual console](virtual-mega-drive.md). Some tests supply a starting
situation directly. A recording supplies the player's button presses.

## Arriving in a new place

**ROM static.** At `$7C14` the game begins a change of scene. It clears
the windows and the list of objects, resets the danger counter and gets
the party's arrival position. The area number tells it which entry to
read at `$9064`. Each entry gives the size of the map and points to the
pieces of scenery, two layers of the picture, the rules for walking,
the local exits and other information such as the music.

The game can build a large area from a small collection of repeated
pieces. A single number on the map selects a square 32 pixels across.
For drawing, that square contains four rows of four smaller pictures.
For walking, the game divides the same square into four places, each
16 pixels across. A path can occupy one corner of a square whose
other corners block the way.

At `$0A6E` the game reads a second list to place local people and objects. A record
gives the game a kind of object, a local number and a position. For
example, two chests can look alike and still use different numbers to
remember whether you have opened them. An arrival event at `$7E02`
can change who appears before the first picture.

**ROM run.** The [placement checks](../../tests/frame/map_objects.h)
followed the lists to their ends. The longest supplied 23 records.
A separate test offered 33 and the game stopped after the 32 places
available to this list. The game has [64 places](display.md#how-a-person-gets-in-front-of-another)
in all, shared between local objects, the party and effects. In one
area [two placements can even use the same place](../original-quirks.md#two-placements-can-share-one-place-in-the-list).

## Deciding whether to take a step

**ROM static.** At `$36CC` the leader starts in the middle of the
arrival square. Once a step begins, the game finishes it before
choosing the next direction. A window or a story event can hold
the party still. Sometimes the story supplies its own directions.

For an ordinary step, the game tries up, down, left and right in that
order. At `$6D9C` it looks up the intended destination. A solid edge
can stop the party. A marked position can lead to an exit or a service.
For ordinary open ground the game also checks for people and obstacles
at `$71D0`. It compares rectangles around the two objects. The size
can depend on the object and the direction of approach.

**ROM run.** In the [movement cases](../../tests/frame/map_motion.h)
two rectangles touching at their last pixel counted as contact.
Moving one of them a pixel farther apart let the step through. With
up and right held together the leader went up on open ground, went
right when only up was blocked and stayed put against both walls.

## Why the last person turns later

**ROM static.** An ordinary step takes 16 movement updates. Each time
the leader advances a pixel, the game first writes down the position
being left. It keeps 64 pairs of coordinates, starting at `$DD00`.
After the last pair it goes back to the beginning and reuses the
oldest space.

At `$3AEE` each follower looks farther back along that trail. Suppose
the leader walks to a corner and turns right. The next person keeps
walking straight to that same corner. The last one takes longer to get
there. Nobody needs to calculate a new path around the wall.

**ROM run.** The [walking check](../../tests/frame/map_motion.h)
followed four people through 66 successive pixel moves. The other
three trailed the leader by 16, 32 and 48 moves. They kept the same
spacing when the list began filling from the front again.

**ROM static.** The picture of the party is a separate job. At
`$11808` the game considers four visible positions. It skips members
with no health left, letting the next living member fill the space.
The current pose determines which pictures to copy. Another entry at
`$1183A` can prepare seven positions. On the world map, boarding
the vehicle hides the ordinary walking party.

**ROM run.** In the [vehicle check](../../tests/frame/map_motion.h)
the game checked both corners of the vehicle's leading edge.
Either could block it. In the open it advanced two pixels per update
for eight updates. A menu stopped movement while the vehicle could
still change its appearance.

## Walking faster

The interactive player now runs
all the original steps at the selected [game speed](music-and-effects.md#when-the-game-runs-faster).
At 2× the same 48 updates take half as long. Earlier recordings can still
use the separate walking rules described below.

**Earlier recordings.** Under the old walking option, only steps the player directs on
foot can change speed. All maps share one setting, initially 1×. Holding the optional
Run button selects 2× for the next step. Releasing it lets the next step
use the chosen walking speed. A step in progress always finishes at its own pace.

**PSIIModern option.** Imagine walking three squares in a straight line.
At normal speed that takes 48 movement updates. At 2× it takes 24.
At 1.5× it takes 32. The [walking code](../../src/game/walking.h)
spreads those updates over the three squares as 11, 10 and 11. On some
updates the leader moves two pixels. The game still remembers the position
between them, so the rest of the party can take the same turn.

The game still [checks for danger](encounters.md)
at the usual places. Arriving sooner can change which random number comes
up, even when the chance setting stays the same.

## Why a pipe can hide a walkable path

**ROM static.** At `$8BBA` the game moves the view as the leader
approaches an edge of a central region. On the world map the view can
wrap to the opposite side. In a town it can stop at the map boundary
while the party continues toward the edge of the screen.

The display keeps some scenery beyond the visible picture. Crossing
a 32-pixel boundary tells the game to replace a row or column of
blocks. At `$8E00` it checks the requests for each layer and sends
the new pieces. The [display](display.md) combines the layers and
characters. The walking check can use a different layer from the one
you see in front of the party.

**ROM run, Rev A.** In a recorded walk through area 37, horizontal
pipes covered different members of the party as the view moved up.
The leader also passed behind a vertical pipe on the turn. Positions
continued to change while parts of the characters were hidden. The
pictures and positions matched the cartridge throughout the walk.

## Seeing the group and finding a way back

**PSIIModern options.** During free exploration the app can rebuild the
nearby foreground and sprites on a copy of the video state. It checks
that a foreground pixel really covered the party and matches the picture
the console produced. Only then does it soften a narrow band along the
pipe. The console still draws its original picture.

The [map](../../src/app/dungeon.cpp) remembers the squares reached by
the leader. Each step reveals up to three squares in each direction.
Imagine walking up one side of a hall and back down the other. You see
one continuous floor even if you never crossed the middle. A bright line
means the terrain blocks the way. If the view simply runs out, the edge
stays open. Walls also stop the view around tight corners.

When the map opens, it checks the walking layer for the current floor.
For another visited floor, it reads the layout from the cartridge again
and uses the same saved steps. Newly visible floor adds no steps to the
history and no shortcuts to the guide. Only a place the party reached can
hold a personal mark.

At a change of floor it records the direction the party
actually took. Imagine dropping through a hole. The trail can tell you
how you reached the lower level, but drawing the trail backwards would
tell you to climb through the ceiling. The return guide instead searches
the known connections in their usable directions. Without a known way
back it says so. A longer route that avoids damaging floors wins over
a shorter harmful one. If both involve damage, fewer harmful steps win,
then fewer steps overall. This is guidance based on experience. A new
obstacle can still change what the party can do.

A chest must appear on screen before its location is marked. The game
keeps its own flag for opening it. That flag, rather than the attempt to
take something, tells the map when to change the symbol. The map never
displays the contents. [Saving and loading](saves.md#how-the-optional-map-follows-a-save)
also restores the discoveries and personal marks for the chosen slot.

## What changes after contact

**ROM static.** A chest at `$561C` or `$567C` reads its own saved flag.
The top bit alone leaves the closed picture in place. A door at
`$56C2` can change its picture in two stages before removing the
obstacle. A different door at `$575E` needs a free place for a new
object. When all sixteen places it checks are busy, it can try again
on a later update.

Some floors change where you are going. At `$6F1C` an entrance can
remember the place to return to. Other floor pieces can drop you to
another level. A harmful floor at `$7108` can flash the screen and
take a point of health from each living party member.

**ROM run.** In the [floor check](../../tests/frame/map_motion.h)
the party started with one, three and zero health points. The flash
and delay covered eight pictures. The party ended with zero, two
and zero. The game also requested a message for the first member.
Staying on that spot without a fresh movement signal caused no damage.

**PSIIModern option.** With Reduce flashes, the [floor effect](../../src/game/battle_pace.h)
uses the colors the game is about to restore. It adds one step of red
where possible instead of turning the screen white. The delay, damage
and sound stay the same at every walking speed.

## Who gets the next turn

**ROM static.** In a normal update at `$7D6A`, the game waits for
the display, moves objects, prepares the characters, checks the
[field menu](field-menu.md) and handles [interactions](towns-and-events.md#who-answers-when-you-press-the-button).
After updating
the windows and pictures it runs any continuing map event. Then it
calls the [danger check](encounters.md) at `$7DA0`. A person changing
direction or a shaking view can also use [random draws](random-draws.md).
Keeping their order matters even when the party avoids a battle.

The game can repeat the walk, load a different map, enter a service
or start a battle. A fight selects mode 20 and hands control back to
the main loop. Mode zero has another route. At `$7DF2` it continues
straight into the defeat screen, which returns to the main loop when
it finishes.

**ROM run.** With random encounters turned off, the
[event check](../../tests/frame/map_events.h) still entered the battle
requested by the story. The [exit check](../../tests/frame/map_exit.h)
followed a separate defeat through the fading picture, the final
button press and the return to the main loop on both releases.
