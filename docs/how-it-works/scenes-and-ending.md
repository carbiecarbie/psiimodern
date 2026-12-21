# Scene figures and the ending

Some places in the game hold figures that are not ordinary people: a
figure that walks off after a delay, two figures that meet in a burst
of light, a ring of flashes. And when the story ends, the game shows
a series of scenes and the credits. Both live next to each other in the
cartridge, at `$4CFC` and `$7590`.

## Figures that act out a moment

**ROM static, both US releases.** Sixteen kinds of scene figure (object
types 39 to 54) share the code from `$4CFC` to `$55A2`. Most are placed
on a map from the area's list. A few are created by the scene code of
an event. Like every [object](display.md), each figure keeps a small
phase number and runs one short routine per update for that phase.

Several figures only set their picture and the shape the party can
touch. Some appear or vanish depending on a story marker or on how many
times a place has been visited. Others act out a short moment. One
waits about ten seconds on the second visit, walks a little to the
left, changes pose and opens a room. In another, one figure walks across
to a second one, both run through a series of poses, a burst appears and
both disappear. A large figure appears in steps and then keeps a slow
two-pose motion. Sixteen bursts flash at random places near their homes,
each with a sound.

The event code and these figures take turns. The [event](towns-and-events.md#what-a-story-event-remembers)
moves a figure to its next phase, for example at `$EA0E`. The figure
adds one to a shared scene step when its part is done, and the event
waits for that step before it continues.

## The ending

**ROM static, both releases.** Mode 8 starts the ending at `$7590`. The
game starts the music, blanks the screen, loads the pictures and a
background and clears the objects. Then it shows six scenes (`$7694`).
Each places a picture on one side, slides it in from off the screen in
a few quick steps, prints a message beside it and waits about twelve
seconds before clearing it. A wide picture then opens from its middle
in seven steps, the music changes and a last message appears.

The credits (`$7804`) scroll upward one pixel every three updates. Every
eight lines the game writes one new row of text out of sight, below the
visible part (`$787E`), with blank gaps between groups. After about
three minutes a few colors change in steps and a last moving figure is
placed. When the end of the credits data is next, the scroll stops with
the last line near the middle of the screen. The game then waits for A,
B or C. Start alone does nothing. It restores the usual screen layout
and returns to mode 0, the logo.

## How the conversion was checked

**ROM run, both releases.** Every instruction of the figures and the
ending was compared with the original processor one step at a time, from
chosen states, with every branch taken both ways and an interrupt sent
at each half tick inside each instruction. One unbroken run also follows
the credits writer through a whole row, 223 instructions. The
[development guide](../development.md#frame-verification) lists the
counts.
