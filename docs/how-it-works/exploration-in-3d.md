# How a flat map gains height

[Back to the chapters](README.md) · [How the party walks through a map](exploration.md) · [How to turn it on](../play.md#exploration-in-3d)

A town in Phantasy Star II is drawn on flat squares, like a tiled floor. The
tower you see is just another part of the pattern. The optional 3D view
makes that tower stand up. As with [battles in 3D](battles-in-3d.md), the game
finishes its picture first. The view then studies it, and never touches
what happens next.

## A plan of the place

Imagine a pop-up book. Someone has to know which parts of the page
stay flat, which ones fold up and where each fold is.

**ROM run.** During a walk, `$F600` holds the number 12 and `$C640`
says which of the 101 areas you are in. The whole map of the area is
already in memory. Each number on it chooses a block 32 pixels across, and the list
at `$6800` says which small squares make up each block. So the view
can also see what lies just outside the screen. It keeps
that part ready, and a building does not pop into place when you walk up to it.

The console paints two layers. In a dungeon, the floor and walls share the one
at the back, and the pipes are on the one in front. In towns and in the
open world, buildings and trees have a layer to themselves with the ground
behind it, so they are already cut out.

## The missing number

**ROM static.** The cartridge says where you can stand and what can hide you. It
never says how tall anything is. A roof and a wall are both just places
where the party cannot go, and so is a pool.

**PSIIModern option.** The heights are our own. We looked at every kind of
block in the six families of scenery and gave each thing a height:
so much for a wall, a little more for a tree, a lot more for a tower. Anything we
were not sure about stayed flat.

Sometimes a thing and its ground were painted together. For a tree
in the snow, the view compares the block with bare snow and lifts only the points
that differ. No new drawing was made. Where a wall leaves the floor behind it
in sight, the plain floor of that place continues, and if there is none, the
spot stays dark.

## Why the ground does not move

The original artists already drew things from a slightly raised viewpoint. A
tower shows its front below and its roof above. The view uses this. A point
at a certain height is placed exactly that many pixels farther south, so that from
straight above the middle of the screen it lands on its original pixel.

Then the viewer comes closer, as if looking into a shop window. Things that stand
tall spread away from the middle of the screen, and the ground, which has no
height, stays put. The feet of the party are on the ground, so they stay as well. This
is why the view can change in the middle of a step and the walk feels the same.
In the open world, where a forest is no larger than a
person, everything leans less.

Mountains and forests have an irregular outline, so every column of their
drawing ends at a different place. Lifting each column on its own left thin
gaps, and the ground showed through as lines. They are now one bent surface.
Neighboring squares share the height at their common corners.

The light comes from the northwest. Each thing leaves its shadow on
the ground to the southeast. Overhead pipes are rounded, with a
shadow of their own. Haze, and the net of leaves in one of the caves, stay as a
flat sheet over everything.

## Who hides whom

A pipe or the top of a tree must still cover the party. The console marks each
small square as in front of the figures or behind them. The view obeys that
mark instead of its own idea of distance. Whoever was hidden in the original
is hidden here too.

An open menu covers part of the front layer, and the pipes behind it are
gone from the console's memory. The view remembers them from the moment before.

On a phone the view stays in the place of the original picture, and it steps down
[in the same way as the battles](battles-in-3d.md#on-a-phone) when the phone can't keep up.

## When something looks unfamiliar

The view compares the map in memory with the picture on the screen. While a
new area is loading they do not agree, and it shows the original picture
until they do. That usually happens in the dark, during the change
of place. Shops, portraits and story scenes are not maps, so they always
stay as they were.

## How it was checked

**ROM run.** A test tool visited 1,705 screens across all 101 areas.
With the viewer placed infinitely far away, every one of them
matched the original picture. Then it walked through 98 of the areas in the
original view, in 3D and switching between them. The game's memory and every
sound sample were equal at the end. The view recognized more than 73,000 pictures
along the way. It set aside 57, all while a new area was arriving, and showed the
original instead. Another 46 differed when put back together. In 45 the new
place was still almost completely dark, and one had a small difference in
its first lines.

One more check looked for pieces that arrive late. It drew the same walks with
a wider part of the map prepared and compared the results. The first version
failed. The shadow of a tower just above the screen appeared suddenly in
towns, so the view now prepares more of the map to the north.

A [smaller test](../../tests/field_view.cpp) uses invented maps and needs no
cartridge. The drawing itself is checked by a [separate tool](../../tests/graphics.cpp),
because it needs a real graphics card.
