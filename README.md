<p align="center"><img src="https://raw.githubusercontent.com/fABsonSwitch/fABsParcool/v0.9.1/fABsParcool.jpg" width="192" alt="fABs’ ParCool"></p>

# fABs’ ParCool

**Newest preview** [v0.9.1](https://github.com/fABsonSwitch/fABsParcool/releases/tag/v0.9.1) · No stable release yet

Run across a wall, vault a fence or swing back to safety with a grappling hook. This Windows client preview is for **your own locally hosted Bedrock worlds**. Parkour actions stay off when you join a remote server.

[Download v0.9.1 for Windows x64](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.1/fABsParcool-0.9.1-client.zip) · [SHA-256](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.1/fABsParcool-0.9.1-client.zip.sha256)

## Changes in v0.9.1

- Wooden and iron zipline hooks now register without experimental settings. This also restores the hook ingredients used by recipes.
- Grab a cable at either hook. Fixed a backward snap near the end of a ride when the local host applied movement twice.
- The grappling hook scatters flecks of the block it catches without breaking it.
- Corrected the visibility checks for Traceur boots and gloves.
- Added support for forward and backward Trick Jump poses in Epic Fight builds that provide the optional flip interface.

**Tested on a clean install** · Both packs loaded automatically. The wooden and iron hooks accepted a rope and the cable rendered between them.

## Movement and gear

| Action | How to use it |
| --- | --- |
| Fast Run and Super Sprint | Hold **Left Ctrl** while sprinting. Keep running to build speed. |
| Vault, Trick Jump and Long Jump | Super Sprint at a low obstacle to vault. Jump for a trick or tap Sneak during a sustained sprint for distance. |
| Crawl, Slide and Hide In Block | Use **F** to crawl, or press it during Super Sprint to slide. Sneak and hold **F** facing stacked hay or leaves to hide. |
| Dodge and Breakfall | Press **Backtick** while moving to dodge. Hold it on landing for a breakfall, adding forward movement to roll. |
| Charge Jump | Hold Sneak while still, then jump. |
| Wall Run, Horizontal Wall Run and Wall Jump | Super Sprint towards a wall and hold Jump. For a side run, jump beside a wall and hold **Backtick**. Jump again beside a wall to push away. |
| Hang On, Climb Up and Castaway | Hold **Semicolon** at a ledge. Jump to climb or face the wall and press Back and Jump with clear space below. |
| Hang Down, Pole Climb and Slide Down | Hold **Semicolon** under a bar, beside a pole or when falling next to a wall. |
| Fast Swim, Dive and Skydive | Hold **Left Ctrl** while sprint-swimming. Sprint-jump over a drop to dive and press Jump again during descent to spread out. |
| Grappling Hook | Attack to fire or detach, Use to reel in, Sneak to let out rope and Jump to release. |
| Ziplines | Craft hooks and rope. Hold **Semicolon** beside a cable while airborne. Jump or release the key to let go. |
| Traceur gear | Boots increase movement bonuses and stamina. Gloves occupy the chest slot. |

## Installation and controls

1. Use Minecraft Bedrock **1.26.60.5** with **LeviLamina 26.60.14** on Windows x64. Back up the world and close Minecraft.
2. Extract the ZIP into the instance’s `mods/` folder. Check that `mods/fABsParcool/manifest.json` sits beside `fABsParcool.dll`. Keep both bundled packs inside that folder. They load automatically. Preserve `config/parcool.json` when updating.
3. Open **End** to learn actions with experience levels. Select **Move HUD** to reposition stamina with the arrow keys, then press Enter to save. Controls use US keyboard names.
4. Install **ModMenuBE** for in-game settings. Use **F8 → ParCool** to change bindings, adjust the stamina display or disable individual actions. Skill learning and stamina costs start enabled and can be switched off independently. In Full Keyboard Gameplay, use ModMenuBE to change End to Delete or open the tree from the menu.

## Compatibility and known issues

- This is an unsigned client preview. Multiplayer, a dedicated server and full Java parity are outside the verified scope.
- Leaving cover sideways can cause a small correction. A grip may briefly dip when crossing a gap, and landing after a side run can show a slight position difference.
- Advanced grapple swings, unusual zipline layouts, wall jumps, complex corners, pole and bar transitions, dive audio, damage timing, gear fit and extended performance tests remain open.
- Epic Fight and Punchy! Moves install separately. Use builds with the pose and dodge interfaces. Older versions can suppress parkour poses. Epic Fight v1.0.3 does not yet include the new Trick Jump interface. Mixed setups with Punchy!, Skill Trees, Physics Pro and other animation mods need further testing.
- Dodge is missing its start sound. Some other action sounds still need comparison.
- ParCool suspends live actions during detected Playback sessions. Recording, seeking, camera behaviour and export still need verification.

**Client SHA-256** `2ae7a3f5abb66c5c7540184aeb49e3bc49d696f6465a08c59a39b80db04f60bb`

[Integration guide](docs/Compatibility.md)
