# Inventory: no infinite backpack here

The original *In Extremis* inventory is wonderfully unforgiving. You don't carry twelve guns, forty healing items and a mountain of spare tanks. You have **specific slots**. A container may remain occupied even when it's empty. And picking up a supply can mean **exchanging** what you're carrying, not just collecting more.

## What the player actually carries

The reconstructed [`Inventory`](../../include/extremis/gameplay/player/player_inventory.h) uses fixed storage rather than an endlessly growing list:

| Slot group | Capacity | Original-style behaviour |
| --- | ---: | --- |
| Cards | **3** | Selection and replacement; not just an unordered keyring |
| Injectors | **2** | Restore health when used |
| Oxygen reserve | **1** | Swap with the main tank when the reserve has more oxygen |
| Mine | **1** | Inventory bomb. DOS places it at the player’s current local position on confirmation |
| Battery | **1** | Supplies the detector or optical equipment system |
| Equipped weapon | **1** | Current weapon plus ammunition |

[`player_inventory.cpp`](../../src/extremis/gameplay/player/player_inventory.cpp) owns transfer and use operations, and [`item_session.cpp`](../../src/app/session/item_session.cpp) handles the interaction with the original panel screens.

## A bottle that swaps instead of filling

Oxygen is a good example of why not to guess. Using a reserve doesn't blindly top up the main tank:

```text
before: main oxygen = 10000; reserve = 50000
after:  main oxygen = 50000; reserve = 10000
```

**X and the inventory require a fuller reserve.** After this example, the 10000 units in reserve are still yours. You can use them again once the active tank falls below 10000. Equal or smaller reserves stay in place. The comparison uses exact ticks even when the displayed percentages match. This safeguard is a [port adaptation](../reference/exe/consumables-and-suit.md#oxygen-after-a-completed-film) to the reversible DOS exchange.

The inventory shows both tanks as whole percentages rounded down. A positive charge below one percent reads `<1%`. When two different charges look equal the selector gives the difference in ticks. An empty bottle and an absent bottle have separate labels. The green HUD bar shows the active tank. The red bar shows health.

Both shortcuts and inventory confirmations start the [full-screen movie](interfaces.md#consumables-and-suit-damage) only after a successful operation. An injector restores an injured player to full health. At full health, Z leaves the dose intact and the inventory skips the confirmation prompt. This is a [quality-of-life adaptation](../reference/exe/consumables-and-suit.md#injector-at-full-health). A used injector occupies its slot with charge zero. Count positive charges for remaining doses. The equipment icons include empty containers.

## Locker operations

**E** opens the selected device. Its wall type determines how to read the parameter at offset +6. A second press acts on the displayed choice. Read the [device catalogue](../reference/exe/campaign-panels.csv) for every wall and the [DOS branches](../reference/exe/consumables-and-suit.md#locker-transactions) for the evidence behind the rules.

| Device or contents | Stock count | Taking or exchanging | Using or returning |
| --- | ---: | --- | --- |
| Supply `3205`, battery `0xxx` | 12 | Install in the single battery slot. Return the previous cell, including zero | Radar or optics. Removing the cell shuts both off |
| Supply, oxygen `1xxx` | 16 | Replace the **reserve** only. The previous reserve stays in the locker | X or inventory swaps a fuller reserve with the active tank |
| Supply, injector `2xxx` | 27 | Check physical slots 1 then 2. A missing slot takes it. A spent injector is returned as `2000`. Two charged injectors block another pickup | At less than full health, Z uses the first charged slot. Inventory allows choosing between two doses. A spent container stays present |
| Supply, cards `3xxx`, `4xxx`, `5xxx` | 9 E, 14 C, 5 N | Fill the first gap, including repeated cards. With all three slots occupied select the exact card to give back or exit | Any card family can replace another. Card checks leave the card intact |
| Supply, DAM10 `6064` | 39 | One bomb. A second stays in its locker | Return it unused or confirm placement in a valid sector |
| Weapon `3104`, families 0–5 | 44 | Classic returns the equipped weapon and its ammunition. Multi equips a new family or returns that family's previous gun and ammunition | Empty guns remain owned. See [weapon modes](weapons.md#optional-multiple-weapon-slots-mws-001) |
| Lift `3002`, unlock `3308`, security `3422`, code enquiry `3508`, map `3606` | 55, 14, 16, 26, 29 | Each keeps its own route, connection, flag, page or map operation | No storage |

Numbers in code font in this table are hexadecimal. Weapon ammunition occupies the low 12 bits of the weapon word. The stock LAB has no separate ammunition, goggles or detector pickup. A charged injector represents one dose even when testing non-stock values. Empty incoming injectors skip spent slots and can fill a gap. The port keeps physical slot order when entering inventory so cancellation never reorders the contents.

**Adapted.** A charged battery or reserve gets an extra comparison screen. A downgrade or tie starts on **No**. Compare exact ticks, including any fraction stored during this party. An absent container leaves the locker empty (`ffff`). An empty container leaves its typed word. The active tank never enters a locker.

**Adapted.** An empty supply locker can hold one carried supply of any family above. Choose the item before confirming the deposit. At B101 S2 W25, keep the last E001 or E009 for lift 2 beyond [connection 13](../reference/exe/code-terminals.md#recorrido-del-nivel-2). The restriction applies to voluntary deposits. The original full-card selector still lets the player choose any slot. An empty weapon locker accepts a spare, unequipped gun in multi mode. A deposit starts on **No** and closes without a pickup movie. None of the 166 stock lockers starts empty.

### Exact charge during a party

The low 12 bits of a timed supply hold whole nominal units. The game splits a returned charge into `ticks / 160` and `ticks % 160`. The wall retains the DOS word and the level keeps the remainder in panel order. Reloading that level restores both parts. For example, 72001 ticks gives `0x11c2` plus one tick. The single-word helper declines a lossy exchange. Live lockers use `items::World` throughout.

The session displays the terms returned by `World::offers`. Confirmation checks the current locker type, word, remainder, inventory slot and replacement before transferring either side. A change of weapon mode during pause invalidates the weapon prompt. Travelling carries the live loadout and saves outgoing panel contents alongside level state. New games and accepted [continuation codes](../reference/exe/password-continuation.md) rebuild the world and apply their templates. The original LAB on disk stays intact.

### Card labels

With [Simplified names](interfaces.md#simplified-names), `L` abbreviates Level in English and `N` abbreviates Nivel or Niveau. A hyphen includes both endpoints. A comma separates additional entries. For example, `Door 11 L19 / Terminals L18-19,21` means connection 11 on level 19 and code readers on levels 18, 19 and 21. A terminal can show codes for other levels. Supply and weapon lockers use zone codes. None of the 28 stock cards opens a locker directly.

Elevator labels group the permitted cabins by level. Only the stops physically served by the current elevator appear on its panel. A security range refers to the numbered security panels on level 22. Boarding also requires all sixteen panels to have been disabled. See the [complete card mapping](../reference/exe/code-terminals.md#nomenclatura-simplificada).

### An early security example

In level 1, the **C001** card can be used at the security reader associated with **door 7**. The card remains in inventory; the reader unlocks the access, and the player still has to open the door normally afterwards. Presenting a wrong card should display the original rejection rather than quietly deleting it from the menu.

The original early map terminal is **not** a seemingly empty locker. It transfers map permission. That distinction is documented in [HUD, map and terminals](interfaces.md).

## Codes, zone tables and other peculiarities

Zone access codes and their target lists are part of the level data. The loader reads them from header `+0x0E` in `GAME.LAB`. The project has also recovered original elevator destinations and locker contents across levels, but the full campaign's interaction chain still needs end-to-end playtesting.

**Do not confuse:**

- A **zone code** used in an interface.
- A **physical card** stored in an inventory slot.
- A **reader state** that has already accepted a card.
- A **door connection-state word** that determines whether a passage is currently traversable.

Those are separate pieces of state. They can affect one another without becoming the same variable.

## Battery, detector and optics

NEW GAME starts without a battery. The first stock battery is in level 2, sector 13 (zero-based). With a charged battery, open inventory with **I**, select **Battery** and press **E**. Use **W/S** or **↑/↓** to select a mode, turn the current one off, or leave it unchanged. **E** confirms and returns to play. Both modes consume the same charge at the same rate and shut off at zero. Either mode lights the battery indicator, and radar is the one that displays contacts.

Optics changes the gameplay image and HUD to green by doubling the green palette channel up to the VGA limit. A palette entry with zero green appears black. Optics suppresses colored lamp tint. Power Surging can darken the green image while the battery still has charge.

A positive replacement battery keeps the current mode. An empty or deposited battery switches it off. Expiry messages identify the disabled system. [Optic system, charge rules and cabinet locations](../reference/exe/colored-lights.md#optic-system-and-battery).

The detector shows up to ten enemy contacts in its own HUD area. It doesn't require direct line of sight: a target can be behind a wall and still register. See [Enemies](enemies.md) and [Interfaces](interfaces.md).

## Inventory bomb

`Inventory::mine()` holds −1 for an empty slot and 100 for the original DAM10. `ZENDOR56` starts level 5 with one. Pickup and recovery light the [HUD indicator](interfaces.md#equipment-and-dam10) immediately. Returning it to an empty supply locker clears the icon. A second bomb stays in its own locker. Cancelling either operation, declining use or failing the sector check leaves the carried bomb intact. Once placed, the world bomb has its own lifecycle and the pocket is empty.

DOS consumes the bomb slot when the inventory choice is accepted. After the arming animation the fuse advances in gameplay and warns of five seconds. The charge flashes and shakes the view at detonation. A blast within 207 horizontal map units on each axis disables an eligible generator and leaves its broken sprite in place. DOS stores that variant in the working LAB when travelling. An armed fuse follows the saved sector index and local coordinates into the destination level. The port implements placement, damage and generator persistence. The DOS arming animation and live timing comparison remain pending. [Bomb timing, damage and generator data](../reference/exe/nests-and-bomb.md).

See the [campaign and input checks](../reference/inventory-validation.md) for verified exchanges and manual acceptance cases.

**Where to look:** [`player_inventory.h`](../../include/extremis/gameplay/player/player_inventory.h), [`level_items.cpp`](../../src/extremis/gameplay/items/level_items.cpp), [`item_session.cpp`](../../src/app/session/item_session.cpp), [`original_interactions.cpp`](../../src/extremis/ui/original_interactions.cpp). Original case studies include the C001/door-7 flow and the map-transfer panel; they are not templates for every panel in the game.
