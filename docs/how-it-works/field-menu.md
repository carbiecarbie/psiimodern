# How the field menu remembers a choice

Imagine giving an item to a friend. First you pick the person
carrying it. Then you pick the item and decide what to do with it.
Only then can you name the recipient. The game can take many screen
updates to get through those questions. Where does it keep the
answers while it waits?

**ROM static** means a rule read from the cartridge program. Numbers
beginning with `$` identify locations. **ROM run** describes an
observation on the [virtual console](virtual-mega-drive.md). A test
can supply a party or a choice directly. **Reference emulator** means
another program running the cartridge independently.

## A choice and a place to continue

**ROM static, both US releases.** While you can walk around, the game
keeps going through the same checks. At `$7D86` it gives the menu
a turn. An event, a window waiting to open or close, an active panel
(a box of choices or information) or a message can make the menu wait.
To open a new menu, the game also checks for movement controlled by
the story and a second sign of an event in progress. If the way is
clear, a new press of the console's C button requests the first panel.
Holding C down does not count as a fresh press on the next update.

### Holding a direction

**ROM run, both US releases.** In the town menu the cursor moved on the
first update and again 32 frames later when Down stayed pressed. Up used
the same interval. At 4× those 32 frames take about 0.13 seconds. A
press that would move one row at normal speed could easily move two.

The menu keeps the normal delay between moves. The [input filter](../../src/app/r4.cpp) counts accelerated frames
in fractions of a normal frame. In the [town menu test](../../tests/r4.cpp)
the next row takes 32 frames at 1×, 64 at 2× and 128 at 4×, about half
a second in each case. Changing direction takes effect immediately.
Outside the menu a held direction still moves the party continuously.

### Choosing a row

When you confirm a row, the [window code](text-and-windows.md#who-gets-the-next-button-press)
keeps its number. The menu at `$9A2A` uses that number to choose
one of five paths. A second number tells it which step it has reached
along that path. A third can keep track of a question inside a question,
such as who should receive the item. When you back out, the game can
[uncover the previous list](text-and-windows.md#opening-a-window-without-losing-the-scenery)
and go back one step in the inner question first. The game can therefore return
to the right question after drawing a list or waiting for a message.

For example, asking to see the party's condition can put several
windows on the list at once. At `$A46C` the game starts with the
first member's panel. It adds one per member and a final panel.
Changing the order of the party works on a copy of the old list.
As each person is chosen, the game marks that entry and skips it
when looking for the next person.

The row you choose counts only the people still on offer. At
`$A4E4` the menu looks up who that row represents. When only one
person remains, the game fills the last place for you. It copies
the finished list back in two steps at `$A53C` and `$A542`.

**ROM run.** In the [menu checks](../../tests/frame/field.h), a
two-member party needed three requests for the status display.
Choosing the second person first put them at the front of the
party. In a separate case, pressing C without releasing it produced
only one new press during the [window sequence](../../tests/frame/layout.h).

**ROM run, both US releases.** In a test with four people, picking
the third person first left the first, second and fourth people
available. Choosing the second row and then the first row gave the
order third, second, first, fourth. The test supplied the row numbers.

## Which presses ask for a sound?

**ROM static.** Opening the menu at `$9A06`, accepting a choice at
`$1106E` and backing out at `$1108A` can all ask for the same short
sound. The [sound program](music-and-effects.md) decides how to
handle each request while the music plays.

**ROM run, Rev A.** In the starting town, opening the list, confirming
a row and cancelling each level sent that request. Moving down the
list by itself did not. Using a healing item sent another request at
`$A022` near the result. These observations tell us what the menu
asked for. What reaches a listener also depends on the sound program
and the playback device.

## Giving or using an item

**ROM static.** A member has room for sixteen items. Before moving
one, the game checks the recipient, the inventory count and the
item. It keeps the answer while it shows a message. That message
can change without changing the answer. If the transfer goes ahead
at `$A358`, the game removes the
mark that says the item is equipped if necessary, shifts the remaining
items forward and adds the item at the end of the recipient's list.

**ROM run, both US releases.** The tests gave a recipient zero,
fifteen or sixteen items. With fifteen, the gift filled the last
place. With sixteen, the original owner kept both items and their
order. Another test used an item on the second member. It left the
inventory before the health display changed. After the delay, the
member's health went from 12 to 32. The other member stayed at 12.

What if you [give the item to its owner](../original-quirks.md#giving-an-item-to-its-owner-can-reorder-the-bag)?
In the [transfer checks](../../tests/frame/field.h), the first of
two items moved to the end of the same bag. With item number 12,
the game refused the transfer to either person.

**ROM run, Rev A.** In a new game the first member started with
three pieces of equipment. After buying a healing item and using it
on that member at full health, the list went from four items back to
three. Health stayed at 19. [A maximum stops the gain](../original-quirks.md#healing-at-full-health-can-still-cost-an-item).
Trying to use the first equipped item instead brought up a message
and left all three in place.

## When a technique costs points

**ROM static.** Techniques use points belonging to the character who
performs them. The game reads the cost from the cartridge and
checks whether the user can afford it. That first calculation
does not spend the points. For a healing technique, the game still
needs a target. The charge at `$AA6A` changes the user's points.
At `$A71C` it changes the recipient's health after a delay.

**ROM run.** One tested technique cost three points. With two,
the game selected a message and left both points in place.
With exactly three and an eligible target it spent all three.
The test also started the recipient at 45 out of 50. The same
healing effect stopped at 50. A rejected target left the user's
points intact. These tests supplied the choices directly and
followed the return to field input.

**ROM run, both US releases.** Another test put the caster first
on screen and the recipient second, in the opposite order to their
records in memory. The caster had seven points more than the price.
After the charge the caster had seven left. The recipient kept
all 30 points and received the healing.

## Replacing equipment

**ROM static.** At `$AB86` the game checks whether that character can
wear or wield the selected item.
It keeps a mark on an equipped item in the inventory as well as a
separate list of what the member is wearing. It can remove bonuses
from the old equipment and calculate the new values before the
display catches up.

**ROM run, both US releases.** In a full input replay Amy exchanged
one piece of armor for another. Her defense went from 88 to 92.
The game also tried to [clear a mark in read-only memory](../original-quirks.md#swapping-equipment-can-target-read-only-memory).
That part of the cartridge cannot be changed by saving. The game had
already changed the equipment in the temporary copy it uses during
play. The party returned to town with the original save still on the cartridge.

**ROM run, both US releases.** A separate test selected the second
item in a bag. With the item unequipped, the game marked it and
entered it in the list of worn equipment. With the same item already
equipped, the game cleared both entries for that choice. The item
itself stayed in the bag.

## When the picture stops responding

**ROM static.** After asking the sound program to do some work,
one travel action checks a number in memory. The check is at `$A246`. It wants
the sound program's completion value. At `$A24C` it goes back and
checks again if the number is different. There is no time limit in
this check.

The display can still pause this work to prepare another picture.
That pause is called an interrupt.
The game chooses which jobs to do at that moment. Reading the
controller is one possible job. The sound program also has its own
pause switch in memory. While that switch is on, it can skip its
usual update even if the main game is no longer paused.

**ROM run, Rev A.** In a preserved example after the sword, the
sound pause switch stayed on. Over the next 785 interrupts the
game never read the controller again. A second input sequence
paused and resumed **before** using the item. That cleared the
sound pause switch. When the game reached the wait, the expected
value was already there. It continued on the first check and read the
controller again. We cannot tell which sound request left that value.

**Reference emulator.** BlastEm and Genesis Plus GX both ran two
short attempts from power-on. The available save was from earlier
in the adventure. In both attempts the party was still in another
area when the recorded buttons were played. Neither emulator showed
the wait at the moments we could observe.

**Unknown.** The first observation ends while the game is still
waiting. It does not prove that the wait always lasts forever.
The second sequence says nothing about whether pressing Start
after the game has stopped reading the controller can help.
The [same starting situation](../original-quirks.md#waiting-for-travel-can-leave-the-pad-unread)
still needs independent reproduction. We cannot say that the original
console would stop responding here.
