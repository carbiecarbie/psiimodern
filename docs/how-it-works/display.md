# How the game builds a picture

**ROM static.** Walk past someone in town. The game has to move the
ground, place both people in the right order and choose which small
pieces of each person to show. It prepares much of that work in ordinary
memory. The display chip has a separate memory and draws the picture
one line at a time.

## From power to the first scene

**ROM static.** At `$0206` the game reads the console version. A cold
start adds up the cartridge from the end of its header to its last word
and checks the sum. On failure it fills the palette with one color and
waits forever. On success it clears the top 512 bytes of work memory,
records the region and leaves a marker. A warm start can skip the sum
and preserve those bytes if the port and marker agree. Both paths clear
the lower 65,024 bytes. The game then sets up the display, uploads the
drum program and prepares the controllers.

**ROM run.** On the supported console both US cartridges passed the
checksum. The version byte is `$A0`. The game skips the write for later
hardware and takes the 60 Hz path. The [startup checks](../../tests/frame/startup.h)
also interrupt a display transfer with Reset. The display can finish
its transfer while the processor is held. The old calls are gone when
the processor starts again.

**ROM static.** The loop at `$029E` keeps reading a choice from memory.
There are seven destinations. The logo at `$72B0` changes colors as its
timer counts down. A new Start press can shorten the wait. The title at
`$7348` has two gradual reveals. The program checks Start during both
of them. If left alone, it sets up a demonstration. If the player presses
Start, it chooses the [opening menu](saves.md). Each screen returns to
the same loop to let the next choice take effect.

## How a person gets in front of another

**ROM static.** An object is a record the game updates, such as a
character, a cursor or a small effect. At `$0304` the game visits 64
records, each 64 bytes long. A zero type means an empty place. Each
other type picks a behavior. There are 69 choices, including several
that do the same work. This is why the number of available places and
the number of choices differ.

A behavior can remove the object, hide it or move it. For a person on a
map the game takes the [camera position](exploration.md#why-a-pipe-can-hide-a-walkable-path)
into account. On a map that wraps around, it can show a person on
the far side of the boundary. A cursor can stay at a fixed screen position.
Objects with depth have a separate calculation at `$0344`. The game
rejects distances outside its range before dividing to project a height
onto the screen.

Think of arranging the visible objects in rows before drawing them.
A row can hold seven addresses. When it fills, the next object goes to
the next available row. At `$04CA` the game visits these lists in order.
A character can use several small pictures, called sprites. At `$0526`
the game gives each sprite its position, size, picture number and link
to the next sprite. The list has room for 80 pieces. A different kind of
record at `$0572` changes background squares instead.

**ROM run.** The [object check](../../tests/frame/startup.h) fills all 64
places at one depth. With one piece each it gets 64 ordered pieces.
With two each it gets the first 80, then an end marker. This limit is
separate from how many sprites the display can show on a single line.

## Getting the pictures across

**ROM static.** A tile is a small square of pixels. The cartridge can
store a group of 32 bytes as a list of colors with masks. A mask marks
which places receive its color. The game reads individual bytes for
the remaining places. Later masks can replace earlier colors. A zero
header means 32 ordinary bytes. A header with its high bit set ends
the stream.

At `$5F74` the game can prepare up to 16 groups at a time. The sender
at `$6018` writes each group, advances the destination by 32 bytes and
reduces the count. An end marker can arrive while the last groups
still need sending. Only after sending them does the next request
move to the front.

A second reader at `$60AC` uses short bit patterns to represent runs of
pixels. An escape pattern spells out a run directly. Every eight pixels
make a row. The first bit of the header selects whether each new row
stands on its own or flips selected bits of the preceding result.
The game can build a picture from the differences between its rows.

**ROM run.** The [display checks](../../tests/frame/display.h) cover
overlapping masks, both kinds of tile stream and the four output
choices at `$6136`. The two outputs that advance through working memory
were supplied directly in tests. **Unknown.** The walk found no normal
caller for the alternate setup at `$60BE`.

## Why a transfer can hold up the game

**ROM static.** The interrupt handler updates the scroll positions.
The common update at `$5C14` checks the controllers, transfers 64 color
words and then transfers the 640 bytes reserved for sprites. Map and
battle updates can have more work. Direct memory access, or DMA, lets
the display chip read the data itself. The main processor waits while
the chip owns the bus.

**ROM run.** Tests fill the four-word input queue, cross the end of
video memory and let the picture finish during a transfer. They compare
the commands, stored bytes, colors, scroll, visible pixels and timing
at that boundary. Repeating the transfer from an earlier instruction
boundary produces the same result.

## Why fades have a particular rhythm

**ROM static.** Each of the red, green and blue components has eight
levels. At `$61EC` a fade from black moves toward a target color, trying
blue first, then green, then red. Moving toward black at `$6268` gives
red first turn. The two white transitions at `$62CC` and `$634E` use
the opposite end of the range. One pass changes at most one component
by one level. The longest trip needs seven changes per component, or
21 passes. Each pass asks for an update and waits before changing the
colors again.

**ROM run.** All 512 colors reached their expected destinations in the
four directed transitions. That counts passes through the color logic.
The [frame chapter](frames-and-late-frames.md) explains why the number of
pictures the player sees can differ.

## From the finished picture to your screen

This part belongs to PSIIModern, not to the cartridge. The console's
picture is 320 pixels wide and 224 high. A modern screen has many more,
so each game pixel becomes a block. With **Exact** every block has the
same whole size. The other two sizes rarely divide evenly. Repeating
pixels would then make some columns wider than others, and that shows
when the map scrolls. PSIIModern first enlarges the picture to the next
whole size and then shrinks it a little. Only the edge of each block is
mixed, so the pixels stay even and sharp.

The **CRT effect** follows the picture through an old set. The video
signal comes first. It carries brightness finely and color coarsely,
which is why colors on a television bleed sideways while letters stay
readable. A beam then draws the 224 lines. A bright spot is wider than
a dark one, so the gaps between lines close in bright areas. Last come
the red, green and blue phosphors in front of the beam and a faint glow
inside the glass. The sums are done on amounts of light, not on stored
color numbers. This keeps the picture about as bright as before instead
of darkening it with black stripes.

A 3D view has more detail than 224 lines can hold. The effect takes the
finished view and averages the light that falls on each line. It runs
on the graphics card after the game has finished its frame. The game
never learns about it, and its rules, timing and random draws are the
same with every choice.

**Volume** multiplies the finished sound just before it leaves. A change
is spread over 20 milliseconds, because a sudden jump would click. At
100% the samples are not touched.
