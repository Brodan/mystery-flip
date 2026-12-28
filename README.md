# mystery-flip
A Flipper Zero application for the Pokémon Gold/Silver/Crystal Mystery Gift feature, compatible with Game Boy Color systems.

# Installation
With the Flipper connected over USB, run `ufbt launch`.
Alternatively, run `ufbt` and copy the resulting FAP file from `dist/mystery_flip.fap` to `apps/Infrared` on the Flipper Zero's SD card.

# Usage
1. The Mystery Gift feature must be unlocked on your current Gold/Silver/Crystal save file. To unlock it, talk to Carrie on the 5th floor of the Goldenrod Department Store. You must also not have a previous gift waiting to be collected.
2. On the Flipper Zero, open the Mystery Flip app, select Configure, and choose the region, gift type, gift, and sender name. The region must match your Pokémon cartridge (USA, ESP, ITA, FRA, or GER; Japanese games aren't supported).
3. On the Game Boy Color, open Mystery Gift from the main menu and stay on the "Press A to link" screen. Don't press A, as the Flipper Zero needs to be the one to start the connection.
4. On the Flipper Zero, point the IR window at the Game Boy Color's IR window from a few centimeters away, and select Start.
5. Mystery Flip will retry until it sees the game finish, or until you press Back. If the Game Boy says you received a gift, you're done, even if the Flipper is still trying. If the game shows "Communication error", press A to return to the link screen.

# How it works
The Flipper Zero acts as a Pokémon Pikachu 2 GS, a pedometer toy that is compatible with the Mystery Gift functionality. Emulating this toy is preferable to emulating another Game Boy Color for two reasons:
- It uses a simpler data exchange to send the gift, since the game doesn't also try to swap Pokémon team data.
- It isn't subject to the daily gift limit that applies between two Game Boy Colors.

The Flipper's IR receiver is made for 38 kHz remotes and can't reliably receive the Game Boy's unmodulated infrared data, so the app relies on the game's predictable timing instead. It only uses the receiver to help detect when the Game Boy has stopped sending and whether the gift went through.

# References
- https://github.com/pret/pokecrystal/blob/master/engine/link/mystery_gift.asm
- https://projectpokemon.org/home/forums/topic/43930-mystery-gift-reverse-engineering-of-ir-protocol/
- https://bulbapedia.bulbagarden.net/wiki/Mystery_Gift
- https://www.serebii.net/gs/mysterygift.shtml
- https://github.com/logickworkshop/Flipper-IRDB/blob/main/Consoles/Nintendo/Gameboy/Pokemon_Silver_Mystery_Gift.ir

# LICENSE
MIT
