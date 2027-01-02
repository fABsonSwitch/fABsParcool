# Optional integration for Windows x64

Fast Run and Fast Swim can operate without companion mods. The public C contract is in [ParcoolApi.h](../include/ParcoolApi.h). It provides a snapshot of the local player and allows cooperating DLLs to hold back ParCool's actions. It grants no access to actor pointers or stamina mutations.

## Reading the local player

Use `GetModuleHandleExW(0, L"fABsParcool.dll", &module)` to borrow a reference to the already loaded module. Resolve `PARCOOL_GET_API_SYMBOL` through `GetProcAddress` as `ParcoolGetApiFn` and request version 1. Check the returned table, its version, its size through the last function used and the function pointer. Unknown versions return null. Release the reference with `FreeLibrary` after the last call. Do not cache the function or table across unload.

Initialize `ParcoolStateV1 state{}` and set `state.structSize = sizeof(state)` before calling `api->readState(actor, &state)`. Pass the exact Bedrock runtime ID or zero for the published local player. A return of 1 gives one coherent copy. Running and fastSwimming report the ParCool actions. Stamina and maximum use native pool units. Exhaustion is an independent flag. A mismatched actor or cleared snapshot returns zero and clears a valid output buffer. Null or short buffers return zero untouched. No remote-player lookup or historical replay state is exposed.

## Providing a veto

Define `PARCOOL_VETO_EXPORTS` before including the header in one translation unit in the provider DLL. Implement the C export `uint32_t fABsParcool_VetoV1(uint64_t actor)`. Return 1 to hold back every ParCool action and key for the given runtime ID and 0 to pass. Actions already running end, including a hang or a zipline ride. Query only a thread-safe local snapshot. Return zero when inactive. Do not throw, access borrowed actors, perform file I/O, wait for the game thread or trigger another movement update.

When both mods are available, call `api->setProvider(ownModule, 1)` with your own HMODULE. Before disabling or unloading, first clear the provider's active flag and then call `api->setProvider(ownModule, 0)`. Re-register after a ParCool reload. Keep these calls outside DllMain. Registration and withdrawal are idempotent. Zero indicates failure, including invalid handles, missing exports and a full 16-entry registry.

ParCool stores full paths and acquires a fresh loader reference for each probe. It drops unavailable entries when queried. A provider removed while a query is in progress can still receive that query. A replacement at the same path before the next probe can be discovered, so providers must gate their own active state. The registry survives world resets. No callback pointer survives a probe. This protocol is available to interested providers and makes no assumptions about other mods adopting it.

### Local compatibility check

With ParCool v0.9.7 on Bedrock 1.26.60.05 and LeviLamina 26.60.14, a separate V1 provider blocked the skill menu and cancelled an attached grappling hook. After the provider withdrew, the menu opened and a new cast attached to the same target. The state reader continued to report equipment changes during the veto. Removing the gloves with boots equipped lowered maximum stamina from 2,800 to 2,400. Leaving the world cleared the local snapshot.

The same session included Epic Fight, Skill Trees and Physics Pro v1.0.3, plus Punchy! and Punchy! Moves v0.2.0-beta.6. This check covered local play.

In a second local run, [Punchy! Moves beta 7](https://github.com/fABsonSwitch/fABsPunchyMoves/releases/tag/v0.2.0-beta.7) let TaCZ 1.2.0-beta.3 animate a Glock 17 while firing. The ParCool menu opened with the pistol equipped. Switching to the grappling hook, iron sword and back to the pistol worked. Switching directly after a sword attack could leave the support hand off the pistol. Selecting an empty slot first restored the grip. The prone pose could twist sideways. Both visual issues also appeared with Moves removed. Other guns and multiplayer still need testing.

## Dedicated server

The server build is a separate DLL for Windows Bedrock Dedicated Server with LeviLamina 26.60.14. It checks the movement, skills, ziplines and grappling hook of players who run the client. Install the same version on both sides. Server owners set `enabled`, `skillTree`, `damageWithoutGlove` and single actions in `config/server.json`.

Hide In Block needs a local host and stays off. Other players do not receive parkour poses. The V1 state reader and veto interfaces belong to the client build. Epic Fight's combat Dodge still needs a locally hosted world.

## Sharing third-person animation

The standalone renderer requires a local animation cache. Run `python -B tools/convert_pose.py <jar>` with the supplied ParCool 4.0.2.0 JAR before building. The converter verifies the archive hash and writes `build/pose/PoseData.h`. Keep this generated file private. The standalone adapter draws the primary local player on recognized 17-, 22- and 26-bone player models. It skips first-person and UI draws, remote players and replay.

ParCool leaves the body to Punchy! Moves unless Moves explicitly releases it through `PunchyMoves_ReleaseBodyV1` for the same actor and tick. Older Moves versions without that export always keep it. Moves 0.2.0-beta.3 requests a ParCool pose for eligible local third-person draws through `fABsParcool_SampleBodyV1`. Moves 0.2.0-beta.1 lacks this integration. Attacking, mining, using an item, raising a shield or taking a hit takes priority over a parkour pose.

Both renderers yield to Epic Fight combat and accepted gestures when the relevant interfaces are available. ParCool also withholds poses when an installed Epic Fight build lacks either `EpicFight_InCombatV1` or `EpicFight_EmoteV1`. Epic Fight 1.0.2 lacks the latter. A first-person hand query or a previous body draw cannot grant third-person ownership.

During a standalone parkour pose the stock cape stays at its torso pivot. The renderer preserves the current flap angles and any scale mask applied by a cloth mod. With Moves installed, Moves handles the cape and restores its own changes after the draw.

A renderer that already owns the local third-person draw can resolve `PARCOOL_SAMPLE_BODY_SYMBOL` as `ParcoolSampleBodyFnV1` using a loaded-module reference as above. The optional export is separate from the V1 function table. It does not provide permission to overwrite another renderer. Pass slot zero, actor runtime ID, simulation tick, dimension, interpolation fraction from zero to one, separate rest and live buffers and `PARCOOL_BODY_FLOATS`. Both buffers use eight raw Bedrock joint transforms in the order documented in the header. Each contains XYZ position in model units followed by XYZ rotation in degrees.

On return 1, use the updated live buffer once in place of the normal body pose. Keep camera visibility, scale masks, item sockets and restoration in the owning renderer. Skip its other body adjustments and held-item offsets for this draw. Prefer active attacks, use actions, equipment changes, gestures and reactions over the optional sample. On return 0 or a missing export, continue rendering normally. The sampler changes no game state and supplies no camera, stamina or action requests.

## Existing optional probes

Epic Fight builds that export `EpicFight_ParcoolV1` can report movement suppression and host inaction separately. In combat a movement lock consumes a Trick Jump request without starting it. Inaction prevents the start of Climb Up. It leaves an accepted climb and a Castaway request alone. Neither check spends Epic Fight stamina.

The query uses the current actor and dimension once per eligible local tick, before acquiring the simulation mutex. The provider checks the world generation, mode and age of both observations. The query cannot authorize spending or cancel an attack.

### Combat Dodge

Epic Fight builds with `EpicFight_ParcoolDodgeV1` can accept a separate ParCool Dodge in a locally hosted world. An equipped Epic Fight dodge takes precedence on a shared key. The host checks the player, world, binding and stamina again before accepting. Survival pays the base Roll cost from Epic Fight once. Creative skips payment. ParCool waits for acceptance before moving and never charges its own meter for that action. Older versions retain Epic Fight's ordinary combat controls.

In combat, Trick Jump can request a forward or backward flip through `EpicFight_ParcoolFlipV1`. Both mods need the new interface. Epic Fight 1.0.3 and ParCool 0.9.0 predate it. Epic Fight plays the Phantom Ascent animation without granting another jump, reducing fall damage or charging stamina. Stride jumps keep the combat pose. A movement lock cancels the request.

The optional rolls use Epic Fight 21.18.0 and Epic ParCool 21.1.0. Build the Epic Fight exportSword tool with support for `--parcool-rolls`, then run `python tools/convert_epic_rolls.py <epic-tools> <exportSword.exe> <epic-fight.jar> <epic-parcool.jar> build/pose/rolls.animation.json` before packaging. The client ZIP contains the converted tracks. Neither JAR is required at runtime.

* Epic Fight's optional `EpicFight_InCombatV1` reports combat mode. Combat alone does not veto speed. When available, `EpicFight_CameraV1(0,0)` mask 2 identifies modal controls and `EpicFight_EmoteV1(actor)` identifies an active gesture. Both withhold speed. Camera pivot ownership alone leaves movement available. The probes neither spend Epic Fight stamina nor reserve its skills.
* Playback ABI v1 is read through `playback_acquire_api` and `getState`. Active replay, replay pause, export, preview and catch-up suppress live movement, skill input, stamina and targeting overlays, cached cables and grapple camera effects. Recording or pausing recording alone leaves movement available. Missing or unsupported interfaces give no signal. ParCool 0.9.5 records two optional v1 state channels, `fabs.parcool.ziplines` and `fabs.parcool.grapple`. Only their recorded geometry is drawn during replay. Reset callbacks clear both snapshots before a seek. Each channel has a 16 KiB limit per record. A large network can omit trailing lines and an oversized cast is suppressed. No world data is changed on playback. See `src/third_party/playback` for the API and licence.
* No Punchy, Moves or Physics Pro body, camera or held-item ownership is inferred from their presence.

## Offline verification

In an x64 MSVC developer PowerShell from the project root, use an isolated scratch folder. The DLLs below are test doubles and must never be deployed. The synthetic probes check the local decision logic and loader lifetimes. Gameplay compatibility still needs client testing.

```powershell
New-Item -ItemType Directory -Force build/interop | Out-Null
Push-Location build/interop
cl.exe /nologo /std:c++20 /W4 /WX /MD /EHa /LD /DPARCOOL_TEST_DLL ../../tests/InteropTests.cpp /FeTestProvider.dll
Copy-Item ./TestProvider.dll ./playback.dll
Copy-Item ./TestProvider.dll ./fABsEpicFight.dll
cl.exe /nologo /std:c++20 /W4 /WX /MD /EHa ../../tests/InteropTests.cpp ../../src/Interop.cpp /FeInteropTests.exe
./InteropTests.exe --fixtures
Pop-Location
```

The fixtures exercise all 1,024 combinations of the ten v1 state flags. To compare the flags and structure offsets directly with the Playback SDK, add `/DPARCOOL_PLAYBACK_SDK_TEST /I"path-to-playback-headers"` to the executable build. The include directory must contain Playback's `abi.h`.

For the Light stamina HUD, supply the local ParCool 4.0.2.0 JAR to `python -B tools/convert_stamina.py <jar>` before compiling. The tool checks the original indexed 9×9 PNG format and writes only the ignored `build/art/StaminaSprites.h`. Keep this generated art private. Run `cl.exe /nologo /std:c++20 /W4 /WX /MD /EHa ../../tests/StaminaBarTests.cpp /FeStaminaBarTests.exe` from the same scratch directory and execute `./StaminaBarTests.exe` to exercise the renderer without the game.


## Traceur’s Gloves

Wear the gloves in your chest slot to get the attack speed bonus with Epic Fight 1.0.3. The bonus applies to the weapon attribute before skill and weight adjustments. Holding a spare pair does not stack it.

We measured the first swing in local Survival with ParCool 0.9.7. The boots stayed equipped, and weight remained at 40. The table shows animation speed multipliers rounded by the combat runtime. We used iron weapons where available.

| Weapon | Empty chest slot | Gloves worn |
|---|---:|---:|
| Sword | 1.0 | 1.1 |
| Greatsword | 1.05 | 1.155 |
| Dagger | 1.0 | 1.1 |
| Longsword | 1.0 | 1.1 |
| Spear | 1.0 | 1.1 |
| Tachi | 1.0 | 1.1 |
| Uchigatana | 1.0 | 1.1 |
| Glove | 1.25 | 1.375 |
| Axe | 0.9 | 0.99 |
| Trident | 0.991 | 1.09 |
| Pickaxe | 1.2 | 1.32 |

These readings cover the opening swing. Damage, hit timing and multiplayer behaviour require separate checks. ParCool alone leaves Bedrock’s attack timing unchanged.

### Gear fit during movement

In local Survival, Traceur’s Gloves and Boots stayed visible on the standard model while crawling unarmed and with a dagger. The test used simulated forward input with Punchy! Moves 0.2.0-beta.7 and Epic Fight 1.0.3. The player crawled 10.34 blocks under a one-block ceiling. In three runs with a shorter ceiling, the player stood up once after clearing the edge.

We also checked the narrow model in game by selecting it directly for dagger, spear and crawl tests. Automatic selection with a real slim account still needs testing.

To compare the glove and boot shapes with Epic Fight after a model update, extract both client ZIPs into the same directory and run the following command from the ParCool checkout.

```powershell
python -B tests/check_traceur_fit.py path/to/fABsParcool path/to/fABsEpicFight
```

The check compares both forearms and both shins on each rig. It catches incorrect attachment points and model dimensions. Check the moving character in game as well, especially when switching into combat.
