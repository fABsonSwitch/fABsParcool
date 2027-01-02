<p align="center"><img src="https://raw.githubusercontent.com/fABsonSwitch/fABsParcool/v0.9.4/fABsParcool.jpg" width="192" alt="fABs’ ParCool"></p>

# fABs’ ParCool

**Newest preview** [v0.9.4](https://github.com/fABsonSwitch/fABsParcool/releases/tag/v0.9.4) · No stable release yet

Run across a wall, vault a fence or swing back to safety with a grappling hook. This Windows client preview is for **your own locally hosted Bedrock worlds**. Parkour actions stay off when you join a remote server.

[Download v0.9.4 for Windows x64](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.4/fABsParcool-0.9.4-client.zip) · [SHA-256](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.4/fABsParcool-0.9.4-client.zip.sha256)

## Changes in v0.9.4

- Fixed blank inventory, armour slot and hotbar icons for Traceur gloves and boots. Both pieces now show their dyed colour.
- Fixed a lost sideways step when leaving stacked hay. The local host now keeps the first step when it has already processed it.
- Hold Use as you switch to the grappling hook to start reeling when it catches. Holding Attack through a switch no longer counts as a new cast.
- Added cauldron dyeing for zipline rope. The item and saved connection keep the colour. The placed cable can still appear dark grey.
- Added compatibility tests for the Punchy! hook model and the way Punchy! Moves hands over player poses.

**What we tested** · On a clean install, both packs loaded automatically. Gloves, boots and rope changed colour in a cauldron. The equipped gear and its icons matched. A six-block zipline connected and could be cut. In a separate Survival test with simulated controls, both sideways exits matched the host and the stationary exit stayed still. The grapple switching change has automated coverage and still needs a live input check.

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
- Diagonal exits from cover and slippery surfaces need more testing. A grip may briefly dip when crossing a gap, and landing after a side run can show a slight position difference.
- Advanced grapple swings, unusual zipline layouts, complex corners, pole and bar transitions, dive audio, gear fit with other animation packs and extended performance tests remain open.
- Epic Fight and Punchy! Moves install separately. Use builds with the pose and dodge interfaces. Older versions can suppress parkour poses. Epic Fight v1.0.3 does not yet include the new Trick Jump interface. Mixed setups with Punchy!, Skill Trees, Physics Pro and other animation mods need further testing.
- Stronger follow-up hits after Dodge and sound levels still need in-game comparison. Please check switching to the hook while holding Use with custom keybindings.
- Placed cables can appear dark grey even with a dyed rope. Colour after reloading, washing and recovering rope with shears needs more testing.
- ParCool suspends live actions during detected Playback sessions. Recording, seeking, camera behaviour and export still need verification.

**Client SHA-256** `b748901fe02d10fdba78fd30e55dc92f3bf0d59fe4ecdcd2f86ae2175e9cd1fa`

[Integration guide](docs/Compatibility.md)
