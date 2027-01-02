<p align="center"><img src="https://raw.githubusercontent.com/fABsonSwitch/fABsParcool/v0.9.8/fABsParcool.jpg" width="192" alt="fABs’ ParCool"></p>

# fABs’ ParCool

**Newest preview** [v0.9.8](https://github.com/fABsonSwitch/fABsParcool/releases/tag/v0.9.8) · No stable release yet

Run across a wall, vault a fence or swing back to safety with a grappling hook. This Windows preview works in **your own locally hosted Bedrock worlds** and, new in v0.9.8, on a **Windows Bedrock Dedicated Server** running the server ZIP. Parkour actions stay off on servers without it.

**For players** · [Download the v0.9.8 client for Windows x64](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.8/fABsParcool-0.9.8-client.zip) · [SHA-256](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.8/fABsParcool-0.9.8-client.zip.sha256)

**For server owners** · [Download the v0.9.8 server for Windows x64](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.8/fABsParcool-0.9.8-server.zip) · [SHA-256](https://github.com/fABsonSwitch/fABsParcool/releases/download/v0.9.8/fABsParcool-0.9.8-server.zip.sha256)

## Changes in v0.9.8

- Added a dedicated server ZIP. Players with the client can learn skills and use their moves, ziplines and grappling hook on a server. Learned skills are saved there. Hide In Block stays off on servers for now.
- Fixed Dodge letting a stronger follow-up hit through. A hit blocked by Dodge now also counts at the right strength against the next one.
- Fixed deadly hits killing a player in the middle of a Dodge, in local worlds and on servers.
- Fixed the grappling rope starting away from the hand in Playback replays.

**What we tested in a local world** · A fresh install loaded both packs automatically. Two Dodges in a row blocked a 40-damage hit and the weaker hits around it with no health lost. The same hit without a Dodge was deadly.

**What we tested on a server** · One player joined a dedicated server on the same PC over the local network, using Bedrock Dedicated Server 1.26.60.6 and LeviLamina 26.60.14. We checked learning and saving skills, running, vaulting, wall runs and jumps, crawling, sliding, ledges, bars, poles, falls, diving, swimming, ziplines and the grappling hook. Dodge blocked hits of up to 500 damage. Saved ziplines were still there after a restart. On a server without ParCool the moves stayed off.

**Playback** · Optional. Record with ParCool installed to see ziplines and casts. With Playback 0.4.4 the grappling rope stayed at the hand in first person, including after seeking forwards and backwards, and a 12-second 1080p60 export completed. This check also used Epic Fight, Skill Trees and Physics Pro v1.0.3, Punchy! v0.2.0-beta.6 and Punchy! Moves v0.2.0-beta.7.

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
| Fast Swim, Dive and Skydive | Hold **Left Ctrl** while sprint-swimming. Extra swimming speed needs Depth Strider boots. Sprint-jump over a drop to dive and press Jump again during descent to spread out. |
| Grappling Hook | Attack to fire or detach, Use to reel in, Sneak to let out rope and Jump to release. |
| Ziplines | Craft hooks and rope. Hold **Semicolon** beside a cable while airborne. Jump or release the key to let go. |
| Traceur gear | Boots increase movement bonuses and stamina. Gloves occupy the chest slot. |

## Installation and controls

1. Use Minecraft Bedrock **1.26.60.5** with **LeviLamina 26.60.14** on Windows x64. Back up the world and close Minecraft.
2. Extract the client ZIP into the instance’s `mods/` folder. Check that `mods/fABsParcool/manifest.json` sits beside `fABsParcool.dll`. Keep both bundled packs inside that folder. They load automatically. Preserve `config/parcool.json` when updating.
3. Open **End** to learn actions with experience levels. Select **Move HUD** to reposition stamina with the arrow keys, then press Enter to save. Controls use US keyboard names.
4. Install **ModMenuBE** for in-game settings. Use **F8 → ParCool** to change bindings, adjust the stamina display or disable individual actions. Skill learning and stamina costs start enabled and can be switched off independently. In Full Keyboard Gameplay, use ModMenuBE to change End to Delete or open the tree from the menu.

## Running it on a server

1. Use **Bedrock Dedicated Server 1.26.60** for Windows x64 with **LeviLamina 26.60.14**. Back up the world and stop the server.
2. Extract the server ZIP into the server’s `mods/` folder. Check that `mods/fABsParcool/manifest.json` sits beside `fABsParcool.dll`. Both packs load automatically. Use the client ZIP only in the game and the server ZIP only on the server.
3. Start the server once to create `mods/fABsParcool/config/server.json`. There you can switch off skill learning or single actions for everyone. Restart the server after a change and keep this file when updating.
4. Every player who wants to use the moves installs the v0.9.8 client ZIP.

## Compatibility and known issues

- This is an unsigned preview. Full Java parity is outside the verified scope.
- Server testing used one player on a local network. Several players at once, play over the internet and players without the mod still need testing. Other players do not see your parkour poses yet.
- Hide In Block does not work on servers.
- Diagonal exits from cover and slippery surfaces need more testing. A grip may briefly dip when crossing a gap, and landing after a side run can show a slight position difference.
- For glove clearance under low ceilings, use [Punchy! Moves beta 7](https://github.com/fABsonSwitch/fABsPunchyMoves/releases/tag/v0.2.0-beta.7) or newer. Both gloves stayed visible on a standard skin while stationary and during a piston-assisted crawl.
- With Epic Fight v1.0.3, wearing the gloves in the chest slot increased opening attack speed by 10% across [11 local weapon checks](docs/Compatibility.md#traceurs-gloves). Standalone Bedrock combat has no equivalent attack-speed attribute in this build.
- Advanced grapple swings, unusual zipline layouts, complex corners, pole and bar transitions, dive audio, gear fit with other animation packs and extended performance tests remain open.
- Epic Fight and Punchy! Moves install separately. Use builds with the pose and dodge interfaces. Older versions can suppress parkour poses. Epic Fight v1.0.3 does not yet include the new Trick Jump interface. Mixed setups with Punchy!, Skill Trees, Physics Pro and other animation mods need further testing.
- Sound levels still need in-game comparison. Please check switching to the hook while holding Use with custom keybindings.
- Close the skill screen and use **Save & Quit** before exiting Minecraft. Closing the game directly during play can produce a LeviLamina warning that ParCool could not be disabled.
- Lighting with third-party shaders and custom texture packs needs more testing.
- Recordings made before v0.9.5 have no cable data. Dense zipline networks and unusually long grapple paths can exceed the recording limit. Custom poses and audio during replays need more testing.

**Client SHA-256** `b215a5ac8800ee7da17cb91d54dc20598bbc35a133a4c17d1a6c57056551d2ba`

**Server SHA-256** `4bd449436ee36ef3eb6bb14109ba75485f71ee6906f8b7735f021f6bc1e91c1a`

[Integration guide](docs/Compatibility.md)
