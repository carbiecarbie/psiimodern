# How a flat battle becomes a 3D one

[Back to the chapters](README.md) · [What happens in a fight](battles.md) · [How to turn it on](../play.md#battles-in-3d)

A battle in Phantasy Star II is a flat picture, 320 pixels wide and 224
high. The optional 3D view shows the same battle with depth. It never plays
a battle of its own. The game finishes a picture, and only then does the 3D
view look at it, work out what is in it and build a small stage to match.
Turn the view off and the original picture is still there, untouched.

## Taking the picture apart

Think of a puppet theater photographed from the front. To rebuild it you
need the puppets one by one, and not just the photograph. The player has
something better than the photograph. It can read the game's own notes.

**ROM run.** While a fight goes on, the game keeps a record for each figure
in memory, starting at `$E000`. A record says what kind of figure it is,
where it stands, what it is doing and which drawing it uses at the moment.
It also has a counter that starts at 48 when a blow lands and runs down to zero.
The party's records begin at `$E400`, the enemies' at `$E800` and the effects'
at `$EC00`.

The drawings use separate groups of tiles, the small squares that make up
every picture. Enemies use the first ones, then come the party and its blows,
then letters and windows, and the grid on the floor has the last ones. The
number of a tile is enough to tell a window from an enemy, even when both are
painted on the same layer.

With the records and the tile groups, the player cuts out each figure whole.
That includes parts the original screen hides. When an enemy is hit, the
game makes it blink by not drawing it every other moment. The 3D view keeps
it in place and lets light do the work.

One detail took some care. The figures on the screen come from the records
of the moment before, because the game writes the new positions while the
old picture is still being shown. The reader keeps the last two sets of
records and uses the older one.

## Giving it depth

The original artists drew the grid in perspective. That gives away where they
imagined the viewer: at a fixed height, looking at a horizon near the
top of the screen. From there, a figure whose feet touch a certain line
of the picture must be standing at one certain distance.

The view puts each figure at that distance and makes it exactly as large as
it needs to be to cover its original pixels. Seen from the original spot,
nothing changes. This is why one view can turn into the other
in the middle of a fight. Move the imaginary camera a step aside, and the
distances begin to show.

Each figure is a stack of its own drawing, a few layers thick, like a
cardboard cutout. It is lit by what happens around it. Edges facing the light
get brighter, and the floor returns a dim reflection. No picture was added. The
colors of sparks and lights are taken from the effects in the cartridge.

This also explains a limit. At rest, the heroes exist only from the waist up.
The original screen covers the rest with windows, and nobody ever drew their
legs for that pose. So the camera never goes where the missing half would show.

## Where the camera goes

A camera that follows a list of moments would work for one battle and fail in
the next. This one follows the records. If a member acts, it moves toward the
target. If an enemy is hit, it holds on that enemy. It measures the figure and stops
before the target would slide under a window. When nobody is acting, it
goes back to rest, since a moving picture behind a menu is tiring to read.

Whoever acts or takes a blow must also stay in the picture. If the chosen spot
would leave one of them outside, the camera steps back toward its original place
until everyone fits. A technique for a whole group is cast from the middle of the
original screen, so there the camera stays back and shows the caster with all
the targets.

Some enemies nearly fill the original screen. For those the camera hardly
moves, because their drawings end where the screen did.

At 2× and 4× speed the player shows only some of the pictures. The reader still
looks at every one of them, so a short blow is never missed. The camera makes
smaller moves instead of faster ones.

## On a phone

A phone draws the same scene with fewer dots. The 3D picture is at most 672 lines
high there and is then enlarged. The game's own windows are drawn later, at
the full sharpness of the screen. Held sideways, the battle fills the screen
behind the buttons. Upright, it stays in the place of the original picture.

Some phones still can't draw it in time, and a late picture makes the sound break
up. So the player compares how long each picture took with how long its
sound lasts, and watches how much sound is still waiting. When pictures keep
taking all of their time and half of that sound is gone, it goes from High to Light,
and from Light to the original picture. A third of a second is enough for that. It does the same after
two seconds that left almost no time to spare. A single slow picture doesn't count.

It never goes back up by itself, or the picture would keep changing during
play. It remembers what worked at each speed, for battles and exploration
apart, until the app closes or the player makes a new choice in the options. The game knows nothing
about any of this. A battle ends in the same state whether the view was
reduced or not.

## When something looks unfamiliar

The view checks that the screen is arranged like a battle before it reads
anything. If something doesn't fit, such as the words after a defeat, it shows the
original picture and tries again at the next one. The same happens if the
driver reports that the graphics card stopped responding. Some drivers can't
report it. Play goes on either way.

## How it was checked

**ROM run.** A test tool started every one of the game's 255 battle
formations and compared 179,564 pictures. It put the separated parts back
together and compared the result with the original screen. All
of them were recognized, and 177,307 matched in every pixel. In the
differences we examined, the original console had run out of sprites on a line
and dropped part of a figure, or an enemy had just disappeared or was fading.

Another check plays the same recorded battle in the original view, in 3D
and switching between them. The game's memory, its save,
the elapsed time and every sound sample must be equal at the end. A
[smaller test](../../tests/battle.cpp) uses invented figures and needs no
cartridge. The drawing itself is checked by a [separate tool](../../tests/graphics.cpp),
because it needs a real graphics card.
