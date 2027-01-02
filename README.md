<p align="center"><img src="https://raw.githubusercontent.com/fABsonSwitch/fABsParcool/v0.9.7/fABsParcool.jpg" width="192" alt="fABs’ ParCool"></p>

# fABs’ ParCool

**Newest preview** [v0.9.7](https://github.com/fABsonSwitch/fABsParcool/releases/tag/v0.9.7) · No stable release yet

Run across a wall, vault a fence or swing back to safety with a grappling hook. This Windows client preview is for **your own locally hosted Bedrock worlds**. Parkour actions stay off when you join a remote server.

[Download v0.9.7 for Windows x64](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.7/fABsParcool-0.9.7-client.zip) · [SHA-256](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.7/fABsParcool-0.9.7-client.zip.sha256)

## Changes in v0.9.7

- Fixed Traceur’s Gloves and Boots disappearing when Epic Fight switches to its combat stance. The gloves now follow the forearms and the boots follow the shins as elbows and knees bend.
- Added separate glove geometry for slim arms. Ordinary movement and inventory views keep the original equipment model.

**What we tested** · Both packs loaded automatically in a clean local world. We checked the gear with an iron sword, then upgraded a v0.9.6 test world and checked switching between an iron sword and a grappling hook, plus a greatsword swing. The second test used Epic Fight, Skill Trees and Physics Pro v1.0.3, Punchy! v0.2.0-beta.6 and Punchy! Moves v0.2.0-beta.5.

**Playback** · Optional. Record with ParCool installed to see ziplines and casts. Recording, seeking, half speed, free camera and a ten-second 1080p60 export were tested with Playback 0.4.4 on v0.9.5. The new material still needs an export check.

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
- For glove clearance under low ceilings, use [Punchy! Moves beta 7](https://github.com/fABsonSwitch/fABsPunchyMoves/releases/tag/v0.2.0-beta.7) or newer. Both gloves stayed visible on a standard skin while stationary and during a piston-assisted crawl.
- With Epic Fight v1.0.3, wearing the gloves in the chest slot increased opening attack speed by 10% across [11 local weapon checks](docs/Compatibility.md#traceurs-gloves). Standalone Bedrock combat has no equivalent attack-speed attribute in this build.
- Advanced grapple swings, unusual zipline layouts, complex corners, pole and bar transitions, dive audio, gear fit with other animation packs and extended performance tests remain open.
- Epic Fight and Punchy! Moves install separately. Use builds with the pose and dodge interfaces. Older versions can suppress parkour poses. Epic Fight v1.0.3 does not yet include the new Trick Jump interface. Mixed setups with Punchy!, Skill Trees, Physics Pro and other animation mods need further testing.
- Stronger follow-up hits after Dodge and sound levels still need in-game comparison. Please check switching to the hook while holding Use with custom keybindings.
- Close the skill screen and use **Save & Quit** before exiting Minecraft. Closing the game directly during play can produce a LeviLamina warning that ParCool could not be disabled.
- Lighting with third-party shaders and custom texture packs needs more testing.
- Recordings made before v0.9.5 have no cable data. Dense zipline networks and unusually long grapple paths can exceed the recording limit. Custom poses, audio and first-person alignment during replays need more testing.

**Client SHA-256** `8332350cdb26366402a1c7e494947d0e4b1eba6d71cc070af4896c00193fed94`

[Integration guide](docs/Compatibility.md)
