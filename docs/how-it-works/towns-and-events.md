# What happens at a counter or a chest

In a shop you can pick an item, choose a person, hesitate at the
price and leave with the same money. At a chest you might have to
come back when someone has room. How does the game remember which
part of a visit you have reached, and which parts are over for good?

## A visit takes several turns

**ROM static, both US releases.** Entering a service puts the game in
a room. At `$8266` it prepares the picture, clears old objects and
windows and chooses the background, portrait and music. The room calls
the counter at `$83EC` on each update. At `$AEE4`, a window waiting to
open, an active panel or unfinished text can hold up the next decision.
The [window system](text-and-windows.md) still gets its turn.

The game keeps two numbers. One identifies the service, such as the
hospital. The other records how far the visit has gone. The first step
can request a greeting. Another can open a list, another can read the
answer and a later one can actually take the money. Step zero sends
the player back outside. The same room can therefore change services
without redrawing everything between questions.

At home, the list of people available and the list of people actually
walking with you serve different purposes. When you rebuild the group
at `$B1B0`, a story marker determines whether the first two places
are already taken or just the leader's. Each new choice goes into the
next place. The other characters keep their own records and belongings.

**ROM run, both releases.** The [counter checks](../../tests/frame/transactions.h)
rebuild the group with each starting arrangement and add the same
person to the next free place. At the [save desk](saves.md#what-the-desk-writes)
they check a refused overwrite, a new name and two ways of leaving
the name blank in each of the four slots.

## How a shop decides what you pay

**ROM static, both releases.** The equipment stores at `$BA54` and
`$BBEA` first check the chosen person's bag. Sixteen items fill it.
If there is room, a mark in the item record tells the store whether
that person can wear it. Someone who cannot wear it can still carry
it if you agree. The item stays in the bag until you equip it.

The checks at `$D108` and `$D128` answer different questions. In areas
that require special equipment, the leader must be alive and wear
one of two suitable pieces to do business. One of those doubles the
listed cost. Selling an eligible item usually brings half its price,
rounded down. With that same equipment in such an area the offer
at `$BEDA` is a flat ten mesetas. The price window also calls `$D128`
so you can see the adjusted cost before buying.

The payment at `$D01C` tries the subtraction first. If the party falls
short, the game puts the money back and reports failure. A successful
payment can add an item or pay for treatment. A sale removes the item,
moves the later items up and credits the party. A deposit uses another
sixteen-place list. Some items cannot go into storage, and taking an
item out still depends on room in the recipient's bag.

**ROM run, Rev A.** In a recorded visit, two sales brought the balance
from 48,943 to 49,643 and then to 50,343. The
[directed checks](../../tests/frame/transactions.h) on both releases also
try one meseta short, exact payment, a full bag and the last free place.
See the [unusual balance limit](../original-quirks.md#one-meseta-can-take-the-balance-past-eight-digits).

## What treatment and travel cost

**ROM static, both releases.** The hospital at `$B828` counts living
people who need health or technique points. Someone short of both
counts once. Multiply that count by the local fee, then apply the
price adjustment. A healthy group skips the charge. Treating a
condition has its own price. Bringing someone back to life through
the regular service at `$B750` has a different rule, twenty times
that person's level. The game can also revive people as part of a
story event.

At the station the game looks through twelve remembered destinations.
It skips blanks and the current town. If it finds an alternative,
it can ask where to go. It charges only after confirmation. The row
you selected leads to an area number. The game reads the arrival
square and converts it to a position on the map. Destinations below
four share a special landing at `$CB76`.

**ROM run, both releases.** In a [hospital case](../../tests/frame/transactions.h)
two people needed care. At 30 per person the bill came to 60, or
120 with the price adjustment. A fallen member stayed down. On a
different journey, the [travel check](../../tests/frame/timed_travel.h)
followed the picture set up at `$C5D8` for two destinations. From there
to the return to the room, 141 pictures passed. There were 120 trips
through the wait and 51 advances of the moving image at `$5966`.

The same checks cover a station fare of 60 or 120, including a last
remembered destination, a refusal and falling short by one meseta.
At another counter, a lesson cost 2,000 for one pupil and 5,000 for
another. The first lesson changed the number of techniques. Applying
the lesson again left the count alone at `$C7E8`.

**ROM run, Rev A.** A station visit started with 26,105 mesetas.
After the player agreed to pay 60, the game already held 26,045
and knew the destination. The departing picture still showed 26,105.
The shop in the new town displayed 26,045. Buying an item for 160
left 25,885 on screen and in memory. The
[display and the game](frames-and-late-frames.md) can finish different
parts of a change at different times.

## What can happen on the way out

**ROM static, both releases.** Four counters share a check at `$D066`.
One particular companion can take an item and leave. She has to be
travelling with the party, alive and able to carry another item.
The storage counter also requires level ten. The game uses the low
four bits of a [random draw](random-draws.md) at `$D096`. Only zero
leads to a second draw. Its low three bits pick one of eight entries
for that counter. The item goes into her own bag. The game then closes
the gap in the travelling order and prepares a follow-up event.

**ROM run, both releases.** With controlled starting numbers,
[the four exits](../../tests/frame/transactions.h) used no draw when
a requirement failed, one when the attempt failed and two when it
worked. The check follows the changed bag and party order as well as
the next random number.

## Who answers when you press the button

**ROM static, both releases.** On the [map](exploration.md) the call at
`$7D8A` first checks whether an earlier interaction can continue.
A new press at `$D7F4` can start a search in the direction the leader
faces. The person in front can turn to face the party. Someone in the
middle of a step may be too busy. Even an empty square has a purpose.
It can be the place to try getting out of a vehicle.

Each placement supplies a kind and a number. The kind chooses among
events, people, chests and special objects. The number picks the
particular one. Two numbers can lead to the same action. Many people
have two sets of replies, with a story marker deciding which one to
use at `$E566`. Other replies depend on the leader's condition and
equipment. The [text reader](text-and-windows.md) looks up the words
in the selected edition.

**ROM run, both releases.** The [contact checks](../../tests/frame/town_events.h)
use all four directions. They include no press, a missing target and
two ways a moving target can be busy. The dialogue cases change the
leader, equipment and story marker separately. One conversation can
even take ten health points from each active member after a wait at
`$E650`. Anyone with ten or fewer reaches zero.

## Why some chests can wait

**ROM static, both releases.** At `$E7C0` the game reads the saved mark
for that chest. An unopened chest has a number describing the contents.
Zero means empty, a positive amount means money and a negative value
identifies an item. Money goes into the shared balance. An item needs
a recipient.

The search at `$E84A` goes in party order. It skips people with no
health and looks through all sixteen places in each bag. If everyone
is down or full, the chest stays available. Once someone can take the
item, the game marks the chest and hands over the item. Some one-time
gifts use the same search with their own saved marks.

**ROM run, both releases.** Of the 93 records checked, four were empty,
14 held money and 75 held items. The 112 placement lists referred to
90 different chest numbers. Two more came from
[special placements in area 17](../original-quirks.md#two-placements-can-share-one-place-in-the-list).
The [chest checks](../../tests/frame/town_events.h) opened one, saved
and reloaded. The second then appeared in the same place. After opening
that one and reloading again, both items remained in the bag and
neither chest returned. The last number, 13, was tested directly.
Its ordinary source is unknown.

A full bag could take an item after a place was freed. Returning after
success gave nothing more. The tests repeated each kind of chest and
four separate gifts both immediately and after loading.

## What a story event remembers

**ROM run, both releases.** Two ways into the event at `$E07A` share
one saved counter. The first visit advanced it to one. The next
advanced it to two and prepared a different event. Saving and loading
between visits gave the same party, money and story marks as going
straight back.

In another check, a copy of an existing save supplied the party and
the original story marks. After those two visits, the counter at
`$CF16` made one of the area 17 chests available again. The test
selected that map directly, took the item and reloaded the game.
The item stayed in the bag. The chest stayed gone.

A different scene at `$DF32` copied all eight character records before
temporarily replacing their belongings. When the group arrived at
`$CE5E`, the game refilled health and technique points and restored
the saved equipment and bags. A scene at `$DE52` used a separate draw
for each of sixteen objects. Making those objects appear with a
single shared delay would also change later draws.

**Unknown.** A forced choice shows what the game does with that input.
It cannot establish that every table entry or combination of story
marks can be reached during an ordinary playthrough.
