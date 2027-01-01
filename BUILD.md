# fABs’ ParCool client build

Target Minecraft Bedrock 1.26.60.5 on Windows x64 with LeviLamina 26.60.14 and levibuildscript 0.6.1. This client uses the [official LeviLamina template](https://github.com/LiteLDev/levilamina-mod-template/tree/82f3e2a1eab40c519eba0ed3427e8e779e6d99c3). [Template-CC0.txt](Template-CC0.txt) covers the template. Keep the original `fABsParcool.jpg` bytes intact.

## Source requirements

The client in `src/` exports `ll_mod_load`. The package check reads the `PARCOOL_BUILD` version marker without executing the DLL. Set `PARCOOL_JAR` to your local ParCool 4.0.2.0 JAR before generating the stamina sprites. The converter checks the source and round-trips each sprite before writing the header under `build/art/`.

The version in `xmake.lua` and `lip.toml` must match. The loader writes the resolved client manifest into `bin/fABsParcool/`. ModMenuBE is optional. The launcher preserves `mods/fABsParcool/config/parcool.json`. Keep the filename in sync with the client and packaging tests if settings storage changes.

## Skill tree checks

Use `python -B tests/verify_skills.py "$env:PARCOOL_JAR" <client.zip>` with the JDK on PATH to compare each packaged icon, parent, order and XP cost with the original archive. Compile and run `tests/SkillTreeTests.cpp` and `tests/LearningTests.cpp` separately with C++20. These check layout, selection and host-side transactions.

In a local world, open the skill tree with End or ModMenuBE. Select a skill to inspect it before spending levels. Drag to pan and use the wheel or the zoom buttons to resize the tree. Check that a locked node shows its prerequisite, that Unlock charges once and that the level-up cue plays. Leave and rejoin to check persistence. Turning off skill learning should make actions available without erasing saved progress.

## Zipline checks

Run `python -B tests/grapple/zipline.py "$env:PARCOOL_JAR"` with JDK 21 or later on PATH. Build and run the comparison from the project root with MSVC.

```powershell
cl /nologo /std:c++20 /W4 /WX /O2 /EHsc tests/ZiplineShapeTests.cpp /Fobuild/motion/ZiplineShapeTests.obj /Febuild/motion/ZiplineShapeTests.exe
if ($LASTEXITCODE) { throw "Zipline comparison failed to compile" }
& ./build/motion/ZiplineShapeTests.exe
if ($LASTEXITCODE) { throw "Zipline shape comparison failed" }
cl /nologo /std:c++20 /W4 /WX /O2 /EHsc tests/ZiplineConnectionsTests.cpp /Fobuild/motion/ZiplineConnectionsTests.obj /Febuild/motion/ZiplineConnectionsTests.exe
if ($LASTEXITCODE) { throw "Zipline connection tests failed to compile" }
& ./build/motion/ZiplineConnectionsTests.exe
if ($LASTEXITCODE) { throw "Zipline connection tests failed" }
foreach ($test in "ZiplineRiderTests","PoseZiplineTests") {
    cl /nologo /std:c++20 /utf-8 /W4 /O2 /EHsc "tests/$test.cpp" "/Fobuild/motion/$test.obj" "/Febuild/motion/$test.exe"
    if ($LASTEXITCODE) { throw "$test failed to compile" }
    & "./build/motion/$test.exe"
    if ($LASTEXITCODE) { throw "$test failed" }
}
```

The 4,096 samples exercise the four shape factories in ParCool 4.0.2.0 against simulated Minecraft vectors, maths and full blocks. Native tests check powered acceleration, fluid drag, slope reversal, selecting hooks, line limits, obstructions, duplicate connections and cutting several lines. These checks do not cover placement or riding in a live world.

Generate the pose cache before compiling the pose check. Run `python -B tools/convert_pose.py "$env:PARCOOL_JAR"` after changes to the clip list. The rider checks cover mounting, motion, release, the collision delay, the volume calculation and the stamina bonus. Pose checks cover the exported hand positions, 361 body orientations and the six-tick fades.

In a disposable local world, try both hooks against each face. Use a rope on the first hook, then the second. Sneak and use the rope on an ordinary block to clear a selection or cycle tension. Check a shared hook with shears, remove one support and reload the world. Test riding with Grab, jumping off, moving through water and running a powered cable with and without gloves. Check the powered texture and audio separately.

## Grappling hook checks

With JDK 21 or later and MSVC on PATH, run these from the project root. The first test calls the supplied ParCool 4.0.2.0 JAR for reference values using a small vector implementation. The second checks targeting and flight against simulated block contacts. Neither test requires launching a world.

```powershell
python -B tests/grapple/reference.py "$env:PARCOOL_JAR"
python -B tests/grapple/camera.py "$env:PARCOOL_JAR"
python -B tests/grapple/audio.py "$env:PARCOOL_JAR"
foreach ($name in 'GrapplePhysicsTests','GrappleGeometryTests','GrappleTests','GrappleInputTests','GrapplePathTests','GrappleCameraTests','GrappleAudioTests','GrappleMeshTests','PoseGrappleTests') {
    cl /nologo /std:c++20 /EHsc /W4 /WX /O2 "tests/$name.cpp" "/Fobuild/motion/$name.obj" "/Febuild/motion/$name.exe"
    if ($LASTEXITCODE) { throw "$name failed to compile" }
    & "./build/motion/$name.exe"
    if ($LASTEXITCODE) { throw "$name failed" }
}
```

## Build

Use a Visual Studio x64 developer PowerShell session with the Windows SDK, C++ tools, clang-cl, xmake and Python 3.11 or newer. Run from the project root. For an offline build, first run the following with the path to a prepared SDK cache.

```powershell
. ./tools/LocalSdk.ps1 -ToolRoot 'C:/path/to/tool-cache'
```

The helper expects `xg/.xmake/packages/`, `llvm/bin/` and `xmake/xmake/` under that directory. It reads the LeviLamina client package, Bedrock data v26.60.5-client.22, prelink v0.8.8 and the two levibuildscript rules. It writes local configuration under `build/` and adjusts this process’s environment. A fresh shell without the helper uses the template’s normal xmake package resolver.

```powershell
python -B tools/convert_stamina.py "$env:PARCOOL_JAR"
python -B tools/convert_pose.py "$env:PARCOOL_JAR"
python -B tools/package.py --metadata
python -B tests/test_package.py -v
xmake f -p windows -a x64 -m release --target_type=client -y
xmake -r -j 2
python -B tools/package.py
```

The source checks work before the client is built. Packaging requires the compiled mod and `PARCOOL_JAR`. The ZIP contains the manifest, DLL, logo and linked behaviour and resource packs under `fABsParcool/`. Packaging converts the two hook recipes, names and sprites from the verified local JAR. The JAR stays outside the archive. Verification checks pack identities, versions, dependencies and contents without the JAR. The checksum sits alongside the ZIP. Use `--out-dir build/another-test` for a changed build of the same version to preserve earlier bytes.

## Verify the staged download

```powershell
$version = python -B -c "import tomllib, pathlib; print(tomllib.loads(pathlib.Path('lip.toml').read_text(encoding='utf-8'))['version'])"
if ($LASTEXITCODE -or !$version) { throw 'Cannot read the client version from lip.toml' }
$archive = (Resolve-Path "build/dist/fABsParcool-$version-client.zip").Path
python -B tools/package.py --verify $archive
$env:PARCOOL_TEST_ZIP = $archive
python -B tests/test_package.py -v
```

In the shared workspace, also run the following with `$workspace` pointing at the directory containing the release checks.

```powershell
python -B "$workspace/ReleaseChecks/check_native_zip.py" $archive ./lip.toml client $version
& "$workspace/Test-ModReleaseSignatures.ps1" -Archive $archive
```

Manual extraction into `mods/` and the launcher placement must both produce `mods/fABsParcool/fABsParcool.dll` with the manifest and original JPEG beside it. Before release, separately verify clean startup, visible gameplay, settings retention, the optional ModMenuBE icon and Playback compatibility in an isolated client. The source checks cannot establish those results.
