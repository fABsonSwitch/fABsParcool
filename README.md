<p align="center"><img src="fABsParcool.jpg" width="192" alt="fABs’ ParCool"></p>

# fABs’ ParCool

Run across walls, vault fences and catch a ledge on the way down. ParCool adds a learnable set of movement skills to locally hosted Minecraft Bedrock worlds on Windows.

## First preview

- Open the action tree with **End**. Select an action to see its level cost and prerequisites. Use **Move HUD** to place the stamina display.
- In **F8 → ParCool**, use ModMenuBE to rebind controls, change the stamina display and switch individual actions on or off. Skill learning and stamina costs start enabled. You can turn either off independently.
- Recent fixes keep held movement from adding extra travel to slides and dodges, reset stamina on death and reduce sideways movement errors when leaving cover.

## Movement and equipment

- **On the ground** — Fast Run, Super Sprint, Crawl, Slide, Dodge, Vault and Hide In Block.
- **Jumps and landings** — Charge Jump, Long Jump, Trick Jump, Wall Jump and Breakfall.
- **Climbing** — Wall Run, Horizontal Wall Run, Hang On, Climb Up, Castaway, Hang Down, Pole Climb and Slide Down.
- **Air and water** — Dive, Skydive and Fast Swim.
- **Gear** — grappling hooks, ziplines, Traceur Gloves and boots, with rope, aiming and camera settings.
- **Optional integrations** — body pose sharing with Punchy! Moves and combat state and dodge coordination with the Epic Fight preview. Each mod installs separately.

## Installation

Use **Bedrock 1.26.60.5** on Windows x64 with **LeviLamina 26.60.14**. Back up your world, close Minecraft and extract the client ZIP from [Releases](https://github.com/fABsonSwitch/fABsParcool/releases) into the instance's `mods/` folder. Check that `mods/fABsParcool/manifest.json` sits beside `fABsParcool.dll`. Keep both packs inside the mod folder. They load automatically. Keep your `config/` folder when upgrading.

**Defaults** — Left Ctrl for fast movement, F for crawling or hiding, the US semicolon key for hanging and the US backtick key for dodging. Install ModMenuBE for in-game settings.

## Testing limits

This is an unsigned Windows client preview for local worlds. Fast Run, Super Sprint, Crawl, Slide, Charge Jump, skill learning, control settings and HUD placement have had in-game checks. Leaving cover sideways can still cause a small correction. Dodge damage timing, advanced traversal, equipment, cross-mod behaviour, replay and multiplayer need further testing. Full Java parity remains unverified.
