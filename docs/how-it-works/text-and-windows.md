# How messages and windows share the screen

The original words come from the cartridge. How does the game turn them into
a message with the right names and numbers, one letter at a time?

Here, **ROM static** means a rule read from the program on the
cartridge. A number beginning with `$` gives its location. **ROM run**
means something we saw by running it on the [virtual console](virtual-mega-drive.md).
Some tests give the game a particular starting situation to see what
it does next.

## Switching original editions

English is the default. Choosing TecToy in the
app uses a second cartridge as a source of Portuguese words and pictures
with lettering. The two languages share the US rules and saves. A player
can change the text before starting or when walking freely.

**ROM static.** The game keeps a working copy of some windows. It fills
that copy at $116A4 and writes changing values into it as you play.
Replacing the entire copy would risk erasing those values. While the game
and sound wait, [the text option](../../src/game/game_text.cpp) updates
only letters belonging to the previous template and one cached font tile.
For a cold start it also calculates the word sum for the in-memory view.
The usual check at $024E still runs. Neither cartridge file changes.

**ROM run.** On both US releases, a round trip in town, outside and in
a dungeon restored the same game state and sound as continuing to play
without the change. [The tests](../../tests/r4.cpp) checked the next
frame too. Once a longer sentence takes more frames to read, the
[random draws](random-draws.md) can naturally differ.

**ROM run, directed cases.** The TecToy selection at $E19E starts
at $1816 and the alternate list at $E6BB gives $1696 for speaker 12.
Only the selected text changes. The [inventor and long messages](../original-quirks.md#the-inventor-overwrites-a-request)
retain the US control flow.

## The new Brazilian Portuguese edition

The new translation from Japanese uses a local
text pack. It keeps the original windows. Imagine two names of four
letters each. Four narrow letters leave more room for the following word
than four wide ones. The [lettering](../../src/game/lettering.cpp) measures
each letter and leaves room for the accents and the tail of the cedilla.
If an item name is too long, the list uses a short name even while the
cursor points at it. The full name remains available in messages.
Job titles also stay still. A longer profile turns its own pages.

**PSIIModern option.** The game still chooses who speaks, what to ask
and what happens when you answer. The [reader](../../src/game/reading.cpp)
takes the names and amounts when that request reaches the front of the
list. The full sentence stays outside the console's memory. A short wait
marker holds the window open. A press can finish the page or advance it.
The button that reveals a question cannot also choose its answer.
The prologue advances automatically and allows an earlier press. The
new-game dream waits for the player. Timed battle notices and the ending
keep their own pacing.

**ROM run, both US releases.** The prologue and new game with the default
name showed the same 42 pages on both releases. A name with a space
between two letters survived a save and restart. A zero in one of its
four cells is a space. The end marker is $C4. In a directed sample the
three commands on the name screen blinked on the same frames as the
originals. The [slot checks](../../tests/game_text.cpp) also transfer
names in both directions between the three editions.

## Two ways to see the same choice

**PSIIModern option.** Original remains the starting view. During play,
press **V** or controller **Y** to switch in either direction. The
[window renderer](../../src/app/windows.cpp) reads the picture and the
choices the game is already keeping. It can show the translated name
in full when the original list used a short form.

Imagine two identical items next to each other. You select the second
one, choose Give and point at a friend. The game keeps the selected
row for each open list. The bright row shows who will receive the item.
The darker rows show the earlier choices, down to the exact copy you
picked. Switching the view changes none of them. During dialogue the
new view uses only the letters already revealed on the current page.

**PSIIModern option.** The [field menu](../../src/app/field_windows.cpp)
uses the pieces of the map that the game saved under each window.
Imagine closing the windows from the top down on a copy of the scene.
The gaps between the new panels now show the same streets, buildings
and people that were behind the old ones. The game keeps its own picture.

The [dialogue layout](../../src/app/dialogue.cpp) measures each letter.
A short word with wide letters can take more room than a longer one.
For the new Brazilian translation, the reader has the entire page ready
before the first letter appears. Enhanced balances the words on that
page and respects deliberate line breaks. It centers each line using
its full width so earlier letters stay in place as the rest appear.
In English and Tec Toy, the game scrolls one row at a time. Enhanced
keeps those rows and uses the prepared text to measure an unfinished line.

When a party member takes damage, the [battle panel](../../src/app/battle_windows.cpp)
shows the new HP immediately. The turquoise bar shrinks over the next
15 displayed frames, about a quarter of a second even at 4×. Another
hit continues from the length you see. Healing takes effect immediately.
The game continues throughout the animation.

**PSIIModern option.** Press **I** or click the right stick in Enhanced
while exploring or using a field menu. Each traveller keeps a separate
bag. With three or four people, the directions let you inspect the
second half of longer lists. The game waits while you look. Close the
view to pick up where you left off, or switch to Original to return to
the same choice. Both shortcuts can be reassigned in Controls.

**ROM run, both US releases.** The [window tests](../../tests/windows.cpp)
followed the second of three identical items to the recipient and back.
With zero, one or two switches at the choices, the console, the sound
and the selected item matched. A shop test also checked the displayed
price while the buyer list covered the end of the original price column.

## One message at a time

**ROM static.** Imagine a battle ends and the game has two rewards to announce. It can
put both requests in a short list. The first number in the list tells
the game which message to prepare. The amount that goes into the
sentence is stored separately. This lets the same sentence work for
different rewards.

**ROM static, both US releases.** The game prepares text in a series
of steps called the reader. At `$110EE` it checks whether the previous
message is still busy. If so, the entire list waits. If the
first place is empty, it stops there too. Otherwise it takes the first
request and moves the other seven forward one place. The empty place
at the end is ready for another request.

A request has two parts. The first identifies a group of messages on
the cartridge. For the second, imagine a list of lengths written at the
front of a book. To find a passage, the reader adds up the lengths
indicated by that second number. This is why two sentences can take
different amounts of space. A [request with a zero second part](../original-quirks.md#a-request-can-leave-the-list-without-producing-text)
can leave the list without producing any text.

**ROM run.** The [message tests](../../tests/frame/text.h) supplied
a full list to both releases. A busy reader kept all eight places.
When the first message could start, the second request became the new
first one. The reader prepared the text in memory and marked it busy.
This busy mark records that a message is in progress. The first letter
can appear later.

## Filling in names and numbers

**ROM static.** At `$11158` the game reads one symbol at a time.
A symbol can be a letter or an instruction for the reader. Some
symbols tell it to insert a name. A character name has room for four
symbols. For a party reference the reader can skip empty places until
it finds someone. A technique name can take five symbols, an item or opponent name ten.
A short name ends at its own stop mark, so it need not occupy all the
available space.

The reader can also insert a number. Suppose the amount is 203.
The game tries to take away 100 until the next attempt would go below
zero. It puts back that last 100. It has counted two hundreds and has
three left. There are no tens and three ones. Once it starts writing
digits it keeps that middle zero. It always writes the ones, even
when the entire amount is zero.

There is room for six digits in the message at `$111F6`. Unused places
at the front disappear. In a panel, a box of information on the screen,
the game keeps columns aligned by writing spaces there instead
(`$11350` and `$113A6`). The balance has room
for eight digits. This difference matters when
[scaling the rewards](rewards.md#changing-the-rewards).

**ROM run.** The directed tests checked zero, changes in digit count,
leading spaces and the largest numbers that fit each tested width.
They also interrupted the reader at `$11198` and `$111B0` on both
cartridges. After each [screen update](frames-and-late-frames.md),
the reader recovered its place and the message reached its end.

## From the sentence to the window

**ROM static.** The reader writes a line break twice. At a page change
it looks ahead. Depending on the following symbol, it may add another
pair of breaks. It keeps the final stop mark in the prepared message.
The display has its own work to do later.

The game keeps a record for each character, a group of details such
as health and learned abilities. At `$112C4` it prepares two lists of
learned techniques for each of eight records. Each list occupies sixteen
places. The game fills the rest with blanks so the next list always
starts at the same distance. At `$1132A` the game selects a window record,
sets its starting position and gives it a choice to track. The setup
at `$116A4` copies a work area from the cartridge so the game can
change a copy in memory.

**ROM run.** The [message and number tests](../../tests/frame/text.h) compared the
prepared lists, the selected window record and the work area with the
original. The following tests pick up the work at the window itself.

## Who gets the next button press?

Imagine choosing a party member from a list that opened over a larger
panel. The game has to remember what belongs under the list. It also
has to remember which set of choices should respond when you go back.

**ROM static, both US releases.** At `$F5AC` the game looks at the
first request to open or close a window. It marks a new opening request
as read and remembers the panel number. The part that draws the window can still
see the request. While it stays at the front, the game leaves the
panel's setup alone. A close request also makes setup wait.

The game uses that panel number to select a job from a separate
list at `$F5EE`. There are 117 places in it. Several places lead to
the same work. For example, numbers 8 and 33 both lead to the
message panel at `$FAFA`. Even zero has a job. When no panel is
asking for a choice, the game can check the current message and
try to start the next one.

Each time it finishes the selected job, the game goes back to
`$F5E0` to see whether to move to the next step. For the party list,
the first step copies a pattern into memory and fills in names. After
drawing finishes, the next step sets up the cursor, the mark beside
the current row. Later visits check the player's choice.

**Inference.** Since these steps happen on different visits, holding
a button during the opening can have a different effect from pressing
it once the cursor appears.

**ROM static.** At `$11064`, confirming saves the row under the
cursor. Cancelling instead asks the game to close a window and
retrieves the earlier panel number from the saved window records.
The earlier panel can take input again without repeating its setup.
[When both buttons are new](../original-quirks.md#confirm-can-win-over-cancel),
the game checks confirm first here.

Closing a window and leaving a menu are separate decisions. At
`$110AE` the game checks for an unanswered question inside the
current choice. If you cancel while choosing who should receive
an item, it can take you back to the action list. Only when there
is no inner question left does it back up the main choice.

**ROM run, both US releases.** The [window test](../../tests/frame/layout.h)
supplied three rows referring to two different members.
The game opened the first panel, then the party list. Cancelling the list brought back the first
cursor. Cancelling again closed the first panel. A tap on the very
update that finished restoring the background opened it again.
Holding the button into the next update produced no second press.
Releasing it cleared the held state.

The test then went back to the list, moved down one row and confirmed.
A message request waited while its window opened. The reader took it
when the window was ready. The next update drew one symbol. A fresh
press asked for faster output. The test compared each picture and
each input read over 60 updates. It supplied the start of each field
update and let the game handle the windows and the buttons.

## Opening a window without losing the scenery

**ROM static, both US releases.** The game builds the picture out of
small squares called tiles. At `$937A` it checks for a window already
being drawn or closed. To start a new one, the view must line up with
a grid of 16 by 16 picture dots. Even a small offset to the side or
up and down can delay drawing. Until then the request waits at the front
of the list.

Before covering a rectangle, the game can save the tile numbers and
their display settings in work memory. It also remembers where that
copy starts. The opening at `$978C` draws from the centre outwards.
The top and bottom have their own border pieces. As the sides spread
apart, more of the contents fit between them.

Imagine opening a smaller panel over the corner of a larger one.
The second copy now contains part of the first panel. When the
smaller panel closes, `$9872` puts the saved tiles back from the edges
inwards. The first panel becomes visible again. Closing that panel
in turn brings back the scenery.

**ROM run, both US releases.** In the [overlap test](../../tests/frame/window.h)
the first request waited through a horizontal and then a vertical
misalignment. The game saved 99 tile entries under the first window
and 88 under the second. A close queued while the second window was
opening waited for its last strip. The test compared all 25 pictures,
including the return to the first panel and the original background.
It used deliberately coloured test tiles so a misplaced square would
show up in the comparison.

**ROM static.** A request for full width takes
[a separate preparation step](../original-quirks.md#full-width-drawing-still-waits-for-another-update).
The game saves the scenery on one visit and draws on the next.
It keeps sixteen places to remember where windows went. After the
sixteenth it goes back to the first place and starts the next
background copy at the beginning of its work area.

**ROM run.** The test started at the last place. It says nothing about how many
windows a player can open at once.

## When a letter appears

**ROM static.** With no window request waiting, the game can read
the prepared message at `$9588`. Each ordinary character takes two
tiles, one above the other. The game advances one column, taking
care to stay on the same row when the column wraps. A line break
has a countdown. At the last line the game can move rows up and
clear space at the bottom. A separate setting lets one update
process several symbols before returning.

Displayed numbers can change gradually too. At `$96EC` the game keeps
the value on screen separate from the value it wants to show. At
`$9722` it can move the displayed number one step closer, up or down.
That lets the game show the change even after it knows the result.

**ROM run.** Each test machine prepared the same message from its
own cartridge. Three successive updates drew one character each.
With a forced line break the first update waited and the next moved
to a new line. A clear erased 96 tile positions in the supplied
rectangle. With immediate output enabled, a single update drew
three characters and stopped at the end marker. A separate test
started at that marker and the message stayed busy. [Finishing the drawing](../original-quirks.md#the-last-letter-can-leave-a-message-busy)
and releasing the reader are separate jobs.

## Can a screen update interrupt another one?

**ROM static.** As the display finishes a picture it can ask the
processor to pause its current work and prepare the next picture.
This request is called a [vertical interrupt](frames-and-late-frames.md).
Its handler, the part of the game that answers the request,
can start a window update at `$5BA0`, `$5BAA` or `$5C0A`. The
battle setup calls it directly at `$86A6`. The battle code blocks
interrupts before that loop and lowers the block after it finishes.

**ROM run.** When the protected drawing finished and control went
back to the battle at `$86AA`, the request was still waiting. The test
stopped there. In a separate experiment the test deliberately lowered
the block. The screen update then started another window update while
the first one still had a row to finish. The game resumed the
interrupted work. That second case demonstrates the effect of the
block. It does not establish that this interruption occurs in play.
