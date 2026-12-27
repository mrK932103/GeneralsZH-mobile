# Generals Mod Fusion — project status

Last updated: 2026-12-26

### Weapon snapshot source identity (2026-12-26)

`Weapon::xfer` now writes the owning `WeaponTemplate` Fusion source ID alongside its name using snapshot version 4. On load, version-4 snapshots resolve the weapon through the source-qualified `WeaponStore` lookup with the explicit base-game fallback; versions 2 and 3 retain the legacy name-only lookup because they do not contain a source field. The load path initializes the absent source as empty rather than inheriting the constructor template's source; follow-up commit `a8dd6e2707bb142b0d34c61b571cd24a7493e4e4` makes this legacy behavior explicit. This prevents a same-named weapon from a sibling selected mod from being substituted when restoring a current Fusion snapshot, without changing the serialized layout of older snapshots.

File changed:
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Weapon.cpp`

Commit: `a7f2fc9c95fadf44657fde6edd7ab5f039e6877a`

Verification: source-level inspection only. No native build, Android build, save/load round-trip, or mixed-mod runtime test has been run.


### ControlBar override source isolation (2026-12-26)

ControlBar overrides were previously keyed only by slot and CommandSet name. Two mods with the same CommandSet name could therefore overwrite or read each other's AddCommandBarButton / RemoveCommandBarButton changes. The override key now includes a length-prefixed Fusion source ID, and CommandSet::getCommandButton queries overrides with its own source ID. Save-game loading decodes the source ID before resolving the stored CommandButton, so duplicate button names resolve to the owning mod. Existing pre-Fusion save keys remain readable as base-game overrides, without changing the serialized field count or save version.

The two script actions now resolve their object template using the current script player's PlayerTemplate Fusion source when available, then use the resolved ThingTemplate source for CommandSet, CommandButton, and override operations. Scripts with no current player still use the legacy base-game template lookup; a dedicated script/map source identity is still needed for mod-owned global map scripts.

Files changed:
- `GeneralsMD/Code/GameEngine/Include/GameLogic/GameLogic.h`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/System/GameLogic.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBar.cpp`

Static source checks confirmed the new API, source-qualified lookup, source-aware save restoration, and legacy-key fallback. No native compile, Android build, save/load round-trip, or mixed-mod runtime test has been completed.


### Remaining ControlBar source lookups (2026-12-26)

The source-qualified CommandSet fixes exposed three more hard-coded command-button lookups in object-specific UI paths. The under-construction cancel button now resolves against the selected object's ThingTemplate source. Build-queue cancel-unit and cancel-upgrade buttons now resolve against the producer's source on each call instead of being process-wide static pointers; this avoids permanently binding the queue UI to whichever mod happened to populate it first. The generic base-game shell buttons remain intentionally unqualified.

Files changed:
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarUnderConstruction.cpp`
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarCommand.cpp`

The audit also confirmed that `CommandSet::parseCommandButton` already resolves each button name using its owning CommandSet's source ID, and that normal and multi-select command-set lookups now pass the owning object's source. Source inspection only; no native/Android build or mixed-mod UI test has been run. Other command consumers outside these audited ControlBar paths remain to be checked.


### CommandSet caller source-context fix (2026-12-26)

The source-qualified CommandSet registry and parser were already present, but two live UI paths still looked up an object's CommandSet by name only: normal command-bar population and multi-selection common-command calculation. Both now pass the owning object's ThingTemplate source ID. The three purchase-science rank CommandSet lookups in normal command population also now pass the active PlayerTemplate source ID, matching the source-aware lookups already used by the science panel and special-power shortcut panel. This prevents a same-named CommandSet from a different selected mod being selected by global list order in these paths. Base-game-only utility buttons continue to use the unqualified overload intentionally.

Files changed:
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarCommand.cpp`
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarMultiSelect.cpp`

Source-inspected only. Native compilation, Android build, and mixed-mod UI tests have not been run. Other CommandSet/CommandButton consumers and the referenced ThingTemplate/Upgrade/SpecialPower/Science/weapon assets still require a complete caller audit.

### Audio definition-owner correction (2026-12-26)

A prior audit found that a Fusion event could successfully fall back to a base-game AudioEventInfo, but AudioEventRTS::getAudioEventInfo() then rejected that cached definition because it compared the definition owner to the event lookup source. The OpenAL cache and streaming paths also used the event lookup source as the audio-file owner. This conflated two identities.

AudioEventRTS now stores the source that owns the resolved AudioEventInfo separately from the source used to look up the event. Assigning a definition records its owner; changing the event lookup source invalidates both cached metadata and the recorded owner. Cached-definition validation compares against the definition owner. Copy construction and assignment preserve it. Renaming an event or rejecting stale cached metadata also clears the stored definition owner, preventing stale source state from surviving cache invalidation. Localization decisions and Android OpenAL sample-cache, file-open and streaming paths use the definition owner, so a base-game fallback uses the base-game/global path while a mod-local event stays in its own mod folder. The music availability scan now sets the event lookup source before assigning the definition; previously the setter invalidated the definition immediately before filename generation.

Files changed:
- Core/GameEngine/Include/Common/AudioEventRTS.h
- Core/GameEngine/Source/Common/Audio/AudioEventRTS.cpp
- Core/GameEngine/Source/Common/Audio/GameAudio.cpp
- Core/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioCache.cpp
- Core/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioManager.cpp

This closes the identified source-identity mismatch in the Android/OpenAL audio path by source inspection. It has not been compiled or tested with actual audio playback; same-named audio files across two mod folders still require a runtime collision test. The separate animated-animation-sound registry work is also source-inspected only.

### Animated sound source isolation (2026-12-26)

`AnimatedSoundMgrClass` previously stored all animation sound-event lists in one global hash keyed only by animation name, and its one-time initialization guard prevented later mod sources from loading their own `w3danimsound.ini`. The registry now keys each list by source ID plus upper-case animation name, records the owning source on each list, and permits each mod source to load its own definitions. Lookup uses the source recorded on the `HAnimClass` first, then falls back to the unqualified base-game definition when a mod has no local entry. Duplicate entries for the same source/name are discarded without replacing the existing list.

Files changed:
- `Core/Libraries/Source/WWVegas/WW3D2/animatedsoundmgr.h`
- `Core/Libraries/Source/WWVegas/WW3D2/animatedsoundmgr.cpp`

Source-inspected only. Native compilation, Android APK build, and mixed-mod animation/audio playback have not been tested. Sound-definition resolution beyond the animation-event registry remains part of the audio audit.

### W3D prototype source-scope correction (2026-12-26)

W3D render prototypes are now indexed by source-qualified cache keys, while their public asset names remain unchanged. A follow-up audit found that cache isolation alone was insufficient: cloning a source-owned prototype could run with the caller's current source instead of the prototype owner's source. `SourceQualifiedPrototypeClass::Create` now restores its stored source around prototype cloning. The base asset-manager creation path also scopes the actual clone to `PrototypeClass::Get_Source_Id()`, including the explicit base-game fallback (empty source), and the Generals-specific scale/recolor creation path does the same before cloning and building its derived prototype. This keeps lazy nested W3D dependencies and texture requests under the selected prototype's source during those operations.

Files changed in this correction:
- `GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/assetmgr.cpp`
- `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`

HTree lifecycle audit also found a compaction ownership defect in `Free_All_Trees_With_Exclusion_List`: when a retained tree moved to a lower array slot, its old slot kept the same pointer. Later full cleanup could visit and delete that pointer twice. The compaction now nulls the moved-from slot, preserving one owning array entry per tree while the source-qualified cache is rebuilt. This is a cleanup correctness fix; it has not yet been exercised by a runtime exclusion-list test.

### HAnim base-game dependency fallback (2026-12-26)

The HTree manager already resolves a mod-local hierarchy first and then falls back to the base-game cache. HAnim lookup was source-qualified but had no equivalent fallback, so a mod referencing a base-game animation could miss an animation that was already loaded in the base namespace. `Peek_Anim` now prefers the current source's entry and falls back to the unqualified base entry only when the current source is non-empty. The three W3D load paths (raw, compressed and morph) now perform duplicate detection against the exact source-qualified key rather than calling the fallback-aware lookup; this is important so a mod can still load an animation with the same name as a base-game animation and correctly override it.

File changed:
- `GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/hanimmgr.cpp`

Source-inspected only; not compiled or runtime-tested.

### Recolored texture cache ownership (2026-12-26)

The team-color texture recolor lookup previously derived its cache namespace from the ambient current file scope. A texture can outlive that scope and be recolored later, so the active source may not be the texture's owning mod. The lookup now builds the recolored cache key from the source ID stored on the original texture itself, matching the source ID already applied when the recolored texture is inserted. This prevents a delayed recolor from resolving or replacing another mod's same-named team-color texture.

File changed:
- `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`

Source-inspected only; not compiled or runtime-tested.

### W3D model-state source scope (2026-12-26)

A call-path audit found that `W3DModelDraw::setModelState` installed the template's source scope only inside the branch that recreated the render object. Its same-model branch still calls `ModelConditionInfo::validateStuff`, which can lazily resolve HAnim assets and validate cached bones without that scope. The scope is now established for the full state transition method and the narrower duplicate scope was removed. This covers both render-object recreation and same-model state changes, including early-return-safe RAII restoration. The separate `validateStuffForTimeAndWeather`, projectile-bone query, pristine-bone query, animation adjustment, frame update and preload paths already establish their own template source scope.

File changed:
- `Core/GameEngineDevice/Source/W3DDevice/GameClient/Drawable/Draw/W3DModelDraw.cpp`

This source-scope correction is source-inspected only; no native build or in-game test has been run.

### Cube/volume texture cache isolation (2026-12-26)

The Generals W3D texture manager previously source-qualified only regular textures. Cube-map and volume texture requests fell back to the legacy base manager, whose cache was keyed only by the lower-case filename. They now use the same source-qualified cache key as regular textures and are created through their concrete texture classes. The cube/volume file constructors accept an optional source ID and store it before their synchronous initialization or asynchronous load can begin, so the texture loader can restore the correct file-source scope. Existing constructor call sites remain source-compatible through the default argument. The runtime change has been inspected but not compiled or exercised in-game.

Files changed:
- `Core/Libraries/Source/WWVegas/WW3D2/texture.h`
- `Core/Libraries/Source/WWVegas/WW3D2/texture.cpp`
- `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`

This is a targeted source-propagation fix, not proof that every W3D asset family is isolated. HAnim/HTree full lifecycle and source propagation, material/effect sub-assets, remaining W3D model/texture dependency paths, and end-to-end faction-to-renderable source propagation still require call-site audits. No native or Android build, nor mixed-mod gameplay test, has been run for this correction.


Latest implementation changes include a repaired three-source faction dependency regression fixture (`b4ac6683`), mod-folder archive path separator normalization (`0845b4a1`), the Zero Hour exact-source ThingTemplate BuildVariations/ObjectReskin parity fix (`f1a7976b`, `1f23a867`), and the earlier source-qualified runtime registry and projectile save/restore work: completed the Locomotor source-aware runtime chain audit and source-qualified current-locomotor save/load restoration; then isolated weapon-linked projectile-stream, laser, and projectile detonation-weapon lookups by their owning source. It resolves slave/parent particle references only inside the owning Fusion source namespace and deliberately does not fall back to base-game or another mod. The existing unqualified overload remains unchanged for legacy callers. FXList carries its owning Fusion source ID into each FX nugget. Tracer and ray-effect ThingTemplate references and particle-system references resolve through that source namespace (with the existing explicit base-game fallback), rather than using unqualified global lookups. This closes three concrete cross-mod collision paths inside FX execution. The mod-folder-aware INI lookup remains the previous foundational change. The native filesystem resolves a requested virtual file to the highest-priority matching archive whose full path is inside that mod folder, while preserving loose-file precedence. INI single-file opens and directory membership checks use this mod-folder lookup; directory scans are filtered to files from that selected mod. Android preflight now tags INI definitions with the selected mod-folder identity, so sibling `.big` archives share one faction namespace. These changes are foundational only; they are not yet compiled or tested, and non-INI runtime registries/assets remain incomplete. OCL and production-prerequisite reference paths have been audited for source-aware lookup; DamageFX now has a source-qualified registry and source-first reference lookup; remaining registries and visual/audio assets still need a full call-site audit.

## Goal (acceptance criteria)

Generals Mod Fusion is an Android launcher/runtime integration for the Generals Zero Hour mobile port. A player can select multiple compatible mods (including Hypersonic, The End of Days, ROTR, Contra RRD, Project X, JOINT and others), then start one normal Skirmish where factions from the selected mods can fight each other.

Each faction must resolve its own definitions and dependencies from its originating mod. This includes, at minimum, INI definitions and all referenced gameplay/runtime assets: units, weapons, armor, upgrades, science, special powers, locomotors, command sets/buttons, projectiles, OCL, FX, particles, AI/build lists, scripts, audio, models and textures. No accidental cross-mod fallback or resource substitution is acceptable. Source mod files must remain unchanged.

A buildable APK alone is not acceptance. Completion requires a successful Android build and a verified mixed-mod Skirmish on the target mobile port.

## Repository state

- Repository: https://github.com/mrK932103/GeneralsZH-mobile
- Working branch: `claude/generals-mod-fusion`
- Pull request: https://github.com/mrK932103/GeneralsZH-mobile/pull/1
- PR status at last known check: open draft; not merged.
- Latest branch commit at this status update: `4658e1e61a8a31d6a6cb1e608be5d3ddd9832aa6` (restores base-game HTree dependency fallback while keeping sibling-mod hierarchy keys isolated; compilation and runtime remain unverified).

## Latest continuation — Locomotor source registry

The Locomotor template parser now reads `INI::getSourceId()` and stores Fusion-owned locomotor templates in a separate source-tagged registry instead of the legacy global NameKey map. A source-qualified lookup scans only templates owned by that source and then permits an explicit base-game lookup; it never selects a locomotor belonging to another selected mod. Same-source override lookup is source-local. The Fusion registry also participates in reset/override-chain cleanup and destruction. The change is mirrored in both `Generals` and `GeneralsMD`.

Files changed:
- `Generals/Code/GameEngine/Include/GameLogic/Locomotor.h`
- `Generals/Code/GameEngine/Source/GameLogic/Object/Locomotor.cpp`
- `GeneralsMD/Code/GameEngine/Include/GameLogic/Locomotor.h`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Locomotor.cpp`

Runtime chain audit update: the owning ThingTemplate's `Locomotor` field is parsed by `AIUpdateModuleData::parseLocomotorSet`, which reads `ini->getSourceId()` and resolves each template through the source-qualified LocomotorStore lookup. `AIUpdateInterface::chooseLocomotorSetExplicit` then builds that object's LocomotorSet directly from the resolved template pointers. This wiring is present in both `Generals` and `GeneralsMD`; it is no longer an unverified gap. A separate save/load ambiguity was fixed: `LocomotorSet::xferSelfAndCurLocoPtr` now writes a version-2 source ID alongside the current locomotor name and restores by both fields. Version-1 saves remain readable using the old name-only match. The regular LocomotorSet snapshot already carries per-entry source IDs in version 2. These code paths have been inspected, but no compile, save/load test, or mixed-mod runtime test was run.

### Weapon-linked runtime references

- `Weapon::newProjectileFired` now resolves the projectile-stream ThingTemplate using the weapon template's Fusion source ID, with the ThingFactory's explicit source-first/base-game fallback and no sibling-mod lookup.
- `Weapon::createLaser` now resolves the laser ThingTemplate through the same source-aware path. Required projectile, projectile-stream, and laser references retain the ThingFactory's checked lookup behavior, so missing dependencies still trigger the existing diagnostic path instead of silently producing a null template.
- `DumbProjectileBehavior::xfer` restores its detonation WeaponTemplate using the projectile object's owning ThingTemplate source ID and the WeaponStore's source-first/base-game lookup. This changes no serialized fields and retains the existing save format.
- Mirrored in `Generals` and `GeneralsMD` (`Weapon.cpp` and `DumbProjectileBehavior.cpp`).
- Commits: `2b69eacd153d34ce8d92ee0c40a8decd8bddca3e`, `3f7d2affcb4e5a8033418e31e16e1b10afbb6354`, `38724936c837078b708ff41b280dbaf423201d08`, `d8a596fecfdf5d5794bd7ffbd750de11be712f70`, `e8fea79f40ab3c144580d39e8034921ed38cbeba`, `e4028e5914412e3c70c7d20f5348bf24fc4a7294`.
- `WeaponSet::xfer` now writes the owning ThingTemplate source ID in snapshot version 3 (non-retail-compatible save mode) and restores the selected weapon set by source-qualified ThingTemplate lookup. Existing version 1/2 saves remain readable. In `RETAIL_COMPATIBLE_XFER_SAVE` mode the format intentionally remains version 1 and therefore retains legacy name-only restoration to avoid changing the retail-compatible wire format.
- Commits: `e47f224d0fcebbe4a50a359d8b07fff76e159fc8` (`Generals`) and `9cd40e9d1eae9c5f1853efb806e19bf50ea451c3` (`GeneralsMD`).
- Verification: source inspection only; no native build, save/load execution, Android build, or mixed-mod gameplay test.

### Locomotor runtime and save/load continuation

- Verified source propagation from the `ThingTemplate` `Locomotor` field through `AIUpdateModuleData::parseLocomotorSet` into `AIUpdateInterface::chooseLocomotorSetExplicit` and each object's `LocomotorSet`; the source-aware parsing/lookup is present in both `Generals` and `GeneralsMD`.
- `LocomotorSet::xferSelfAndCurLocoPtr` now serializes the current locomotor's source ID as version 2 and restores by name plus source. Version 1 save data still uses its historical name-only match. This prevents the current-locomotor pointer from binding to a same-named sibling-mod template after load.
- Commits: `5073ec1ceaa145e8b88f38ac498a27eed6481da2` (`Generals`) and `88f0a24f3d9396146df94f0913876f7f968dbfe0` (`GeneralsMD`).
- Verification: source inspection only; no native build, save/load execution, Android build, or mixed-mod Skirmish test.

## Implemented in the branch (not equivalent to end-to-end completion)

- Particle-system snapshot serialization is version 2: each saved particle system carries its owning Fusion source ID, and load resolves the template in that exact source namespace. Version-1 snapshots remain readable through the legacy name-only path. Destroyed/non-saveable entries write the matching empty source field in version 2 so the stream stays aligned.
- Particle texture preloading iterates both the base-game template registry and the source-qualified Fusion template registry, so textures declared by selected mods are included in the preload pass.
- ParticleSystemManager exposes a source-qualified parent/slave-template lookup. The legacy overload is unchanged; the new overload is exact-source only. Runtime `SlaveSystem` resolution now uses exact-source lookup for Fusion templates, with no cross-mod or base-game fallback.

- FXList now propagates its source ID into every FXNugget. TracerName, RayEffect template references and ParticleSystem nugget references use source-qualified registries, preventing same-named effects from another selected mod from being substituted at runtime.

- Android-side multi-mod selection and read-only BIGF/INI preflight work.
- INI declaration/reference inventory and conservative dependency tracing.
- Source-qualified faction-root catalog and N-way conflict diagnostics.
- Deterministic INI namespace planning and virtual asset-path planning.
- A conservative BIGF builder that refuses unsafe conflicts rather than silently overwriting source data.
- Native prototype work for source-tagged INI loads, mod-folder-aware archive lookup for INI files, PlayerTemplate source identity, combined Skirmish faction listing/selection, source propagation into player creation, and source-qualified weapon registration/lookup.
- ThingFactory has an explicit exact-source lookup API; ThingTemplate BuildVariations and ObjectReskin references now use exact-source resolution for Fusion-owned definitions.
- ArmorStore has a separate Fusion armor registry keyed by source identity and armor name; INI ArmorSet references resolve against their source mod first, then base-game definitions. Mirrored in Generals and GeneralsMD.
- UpgradeTemplate carries source identity; UpgradeCenter registers and resolves same-named upgrades within the owning Fusion source, while legacy lookups are restricted to base-game entries. INI Upgrade references use the source-aware lookup. Mirrored in Generals and GeneralsMD.
- SpecialPowerTemplate carries source identity; same-named powers are registered in separate source namespaces, source-local overrides remain isolated, and INI references prefer the selected source with base-game fallback. Mirrored in Generals and GeneralsMD.
- Some source-aware validation and script matching.

## Continuation — repair the three-source dependency regression fixture

The existing N-way regression test for AlphaMod, BravoMod and CharlieMod used double-escaped newline sequences in its Java string literals. At runtime those strings contained literal `\\n` text rather than line breaks, so the test did not reliably feed three valid PlayerTemplate/Object INI blocks to the parser. Replaced the 15 double-escaped sequences in that test fixture with normal Java newline escapes. The test now supplies actual multi-line INI text for all three mod sources while keeping the same-name `SharedCommandCenter` collision scenario.

File changed:
- `android/app/src/test/java/com/generalsx/zerohour/FusionFactionDependencyPlanTest.java`

Commit: `b4ac668341324996a5a217e6bad5688f2915d22b`.

Verification: inspected the committed fixture text and confirmed the Java source now contains ordinary `\\n` escapes. The JUnit test itself was not executed; no Android/Gradle build was run.

## Continuation — normalize mod-folder archive path separators

The native mod-folder archive resolver previously compared the selected mod-folder string and each archive path as-is. Android and archive registration can supply equivalent paths with different slash styles, causing a valid source archive to be skipped. `ArchiveFileSystem::getFileInstanceForMod` now normalizes backslashes to forward slashes in both paths, trims duplicate trailing separators from the folder, and keeps a trailing slash for a directory-boundary match. This prevents prefix collisions such as a folder named `ModA` matching a sibling `ModAB`.

File changed:
- `Core/GameEngine/Source/Common/System/ArchiveFileSystem.cpp`

Commit: `0845b4a135767e0a2af4f172ece311ee8881309f`.

Verification: source-level review only. No native build or runtime archive lookup test was run. Add regression coverage for mixed separators, sibling folders, priority order, loose-file precedence and missing source files before relying on this path in a live match.

## Continuation — exact-source ThingTemplate references in the Zero Hour engine

A parity gap was found between the two engine variants. The Generals engine already exposed an exact-source ThingTemplate lookup (no base-game substitution) and used it for `BuildVariations` and `ObjectReskin`. The Zero Hour / `GeneralsMD` engine had the same source-qualified registry, but its corresponding references still used the source-first lookup that may fall back to a base-game template. This could silently select a base-game definition when the selected mod's own referenced variation or reskin was missing.

The Zero Hour engine now mirrors the exact-source API and uses it for both `BuildVariations` and `ObjectReskin`. A missing same-source reference remains missing instead of being replaced by a same-named base-game definition. This does not search another selected mod and does not change the general source-first/base-game fallback API used by callers that intentionally allow shared base-game dependencies.

Files changed:
- `GeneralsMD/Code/GameEngine/Include/Common/ThingFactory.h`
- `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp`

Commits:
- `f1a7976b6fc45fbbb5b75441161e516344073613` — declare exact-source lookup in the Zero Hour ThingFactory.
- `1f23a867c08db5ea27fcfefeaea2912400c35355` — use exact-source lookup for Zero Hour build variations and reskins.

Verification: source inspection and anchor-checked edits only. No native build, Android build, unit test, save/load test or mixed-mod Skirmish was run.

## Science isolation implementation

Science IDs are now generated from the source-qualified key `sourceId::scienceName` for Fusion sources; base-game entries retain their legacy unqualified key. INI single-science fields and science vectors pass the active INI source into the resolver, so prerequisite references and fields such as `RequiredScience` resolve to the correct mod namespace. `ScienceInfo` stores source ID and original internal name; duplicate/override matching is source-local. Player science state, acquisition, prerequisite checks, purchasing, and existing save vectors store the resulting `ScienceType`, so the qualified ID is carried through those paths without changing the save-vector layout. The API also has a source-aware `getScienceFromInternalName` overload. Mirrored in Generals and GeneralsMD.

Known limitation: the engine's `ScienceType` remains a NameKey hash value, so a theoretical hash collision is still possible. Build, save/load, multiplayer synchronization, UI selection and mixed-mod match tests are not verified. Source-first/base fallback is implemented in both Generals and GeneralsMD.


## Critical known gap

The source-aware INI entry point now parses the selected mod-folder path from the source identity and resolves files through `getFileInstanceForMod(...)`. That lookup searches the per-virtual-path archive priority list and accepts only archives whose full archive path is within the selected mod folder. The public FileSystem wrapper accounts for loose-file precedence. INI directory enumeration is still sourced from the merged virtual filesystem, then filtered by the mod-folder lookup before loading. The lookup now normalizes slash/backslash separators in both the selected mod-folder path and archive path before checking the folder boundary. This path has not been compiled or tested; archive priority, sibling archives, duplicate paths and missing-file fail-closed behavior remain to be verified.

Many non-INI runtime registries now have source-qualified lookup paths, but every caller still needs a complete source-context audit. The remaining high-risk areas include AI/build lists, teams and scripts, plus runtime audio, model, texture, animation and other asset loading. The source-aware registries do not by themselves prove that every gameplay path carries the correct faction source.

## Remaining work — required before calling it complete

1. Verify mod-folder source lookup against actual managed archive paths and archive priority ordering; add tests for mixed slash styles, sibling archives, duplicate paths, loose-file precedence and missing-source fail-closed behavior.
2. Wire every source-tagged INI load path through the mod-folder lookup, including all startup INI entry points; verify missing source files fail safely.
3. Complete the call-site and source-context audit across faction-dependent runtime systems: ThingTemplate (the registry is source-qualified; remaining callers still need auditing), Armor, Science, SpecialPower, Upgrade, Locomotor, CommandSet, CommandButton, projectile/OCL/FX/particle systems, AI/build lists, teams/scripts, audio and model/texture assets. Do not treat a source-aware registry as complete until all relevant callers use it.
4. Make asset/dependency resolution source-aware at runtime, not only in preflight planning.
5. Add tests with two archives containing the same relative INI/resource paths but different contents; prove each selected source resolves its own content and that missing source assets fail safely rather than falling through to another mod.
6. Build the Android/native project, resolve compile/link/runtime failures, and run a real mixed-mod Skirmish on the Android port.
7. Package and verify the final APK and provide the exact tested build/version and limitations.

## Verification status

- Android build: NOT VERIFIED.
- Native build: NOT VERIFIED (including the new particle-system snapshot version-2 change).
- Automated tests: NOT VERIFIED.
- Android device/emulator test: NOT VERIFIED.
- Mixed-mod Skirmish: NOT VERIFIED.
- Final APK: NOT BUILT / NOT DELIVERED.

Do not describe the project as finished until all required checks above have evidence.

## Continuation protocol for future chats

1. Read this file first, then inspect the latest commit on `claude/generals-mod-fusion` and the open PR.
2. Continue on this same branch unless there is a documented reason not to.
3. Before editing, inspect the current implementation and relevant call sites; do not rely on an old chat summary as a substitute for source inspection.
4. Commit each coherent change. After each change, update this file with the new commit, what changed, and exactly what was or was not verified.
5. Never claim a build, test, APK, or playable match exists unless it was actually run and its result recorded here.
6. Do not ask the user to restate the project requirements in a new chat. This file is the continuity record.


ObjectCreationList dependency audit: OCL definitions are stored in a source-qualified registry for Fusion INI sources. OCL references resolve the selected source first and may explicitly fall back to the base-game registry; they do not search another selected mod. OCL nuggets carry their owning source ID into runtime object/particle lookups, including transport/container/payload ThingTemplate references and debris object creation. ProductionPrerequisite unit names resolve against the owning source without cross-mod fallback. This audit confirms the current call paths in `ObjectCreationList.cpp`, `INI.cpp`, and `ProductionPrerequisite.cpp`; it is source inspection only, not a compile or gameplay test.


DamageFX source isolation: Fusion `DamageFX` definitions now use a separate registry keyed by the composite `sourceId::DamageFXName`, while ordinary base-game definitions remain in the legacy registry. INI references resolve the active source first and may fall back to base-game DamageFX, but never to another selected mod. The change is mirrored in Generals and GeneralsMD; the shared INI parser now passes its active source ID into the lookup. This prevents same-named damage effect sets in different mods from silently replacing each other. NameKey hashing retains the engine's theoretical collision risk. Compile and runtime validation remain outstanding.

## Continuation — source-aware LocomotorSet parsing

The runtime link identified as missing in the previous continuation is now wired: `AIUpdateModuleData::parseLocomotorSet` obtains the active INI source ID and resolves each named Locomotor through the source-qualified `LocomotorStore::findLocomotorTemplate(name, sourceId)` overload. When the INI has no Fusion source ID, the parser retains the original legacy NameKey lookup. This means same-named Locomotor definitions in two selected mods no longer cause a unit's LocomotorSet to select whichever mod happened to populate the global name map. The change is mirrored in both `Generals` and `GeneralsMD`.

The Zero Hour / `GeneralsMD` path retains its existing Android robustness behavior for unresolved Locomotor names (warn and skip the bad entry rather than aborting the whole INI load). The `Generals` path retains its original missing-template error behavior. The parser change is source inspection only: native compilation and mixed-mod runtime tests have not been run.

Files changed:
- `Generals/Code/GameEngine/Source/GameLogic/Object/Update/AIUpdate.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Update/AIUpdate.cpp`

Next required audit: check LocomotorSet upgrade/replacement and any other runtime paths that resolve locomotor names outside this INI parser; then continue with CommandSet/CommandButton and the remaining source-dependent registries/assets.

## Continuation — preserve Locomotor source identity in snapshots

A second Locomotor cross-mod path was found during the call-site audit: `LocomotorSet::xfer` previously saved only a template name, then restored it through the legacy global name map. That could reconstruct a mixed-mod unit with a sibling mod's same-named Locomotor after save/load or snapshot transfer.

The LocomotorSet transfer format is now version 2 and writes each Locomotor's source ID beside its template name. Version-2 loads use the source-qualified lookup; version-1 data remains readable and uses the legacy name-only lookup because old saves have no Fusion source metadata. `Locomotor` exposes a read-only accessor to its template's source ID for this transfer. Changes are mirrored in Generals and GeneralsMD.

Files changed:
- `Generals/Code/GameEngine/Include/GameLogic/Locomotor.h`
- `Generals/Code/GameEngine/Source/GameLogic/Object/Locomotor.cpp`
- `GeneralsMD/Code/GameEngine/Include/GameLogic/Locomotor.h`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Locomotor.cpp`

This is source-level implementation and compatibility inspection only. No native build, save/load test, network test, or mixed-mod Skirmish has been run. The LocomotorSet source identity is now preserved on its transfer path; continue auditing other snapshot/reference paths and then proceed to the next runtime registry.

## Continuation — source-qualified CommandSet and CommandButton namespaces

The shared ControlBar layer now gives each parsed CommandButton and CommandSet a Fusion source ID. Parsing uses the active INI source to find/create definitions in that source namespace; same-named buttons/sets from sibling mods no longer override one another. CommandSet entries resolve their referenced CommandButtons using the owning CommandSet's source ID, with an explicit base-game fallback and no sibling-mod fallback. Legacy name-only ControlBar lookups are now restricted to untagged base-game definitions, so old callers cannot accidentally select a Fusion mod's same-named UI definition.

Runtime call sites now use the source-aware lookup for:
- Object command sets used by ControlBar's special-power availability scan, using the owning ThingTemplate source ID.
- Player-template science-purchase and special-power-shortcut command sets, using PlayerTemplate's Fusion source ID.
- CommandButtonHuntUpdate's owning object and target object command sets in both Generals and GeneralsMD.

Files changed:
- `Core/GameEngine/Include/GameClient/ControlBar.h`
- `Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBar.cpp`
- `Generals/Code/GameEngine/Source/Common/INI/INICommandButton.cpp`
- `GeneralsMD/Code/GameEngine/Source/Common/INI/INICommandButton.cpp`
- `Generals/Code/GameEngine/Source/GameLogic/Object/Update/CommandButtonHuntUpdate.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Update/CommandButtonHuntUpdate.cpp`

Important remaining work: audit every other ControlBar and gameplay caller that obtains a CommandSet or CommandButton by name, plus the CommandButton field references (ThingTemplate, UpgradeTemplate, SpecialPowerTemplate, weapon/science/asset references) to ensure each reference resolves from its owning source. This change is source-level only; no native build or mixed-mod UI/gameplay test has been run.

Additional hardening: the legacy `findNonConstCommandButton(name)` and `findNonConstCommandSet(name)` implementations now explicitly ignore source-tagged Fusion entries. This preserves their base-game semantics and prevents unconverted legacy callers from accidentally selecting whichever mod was loaded most recently.


Weapon / projectile / OCL / FX follow-up audit (source inspection): the current WeaponTemplate stores its Fusion source ID and registers same-named weapons in a separate source-qualified collection; weapon overrides are resolved within that source. WeaponTemplate::postProcessLoad resolves its projectile ThingTemplate, fire OCL, and projectile-detonation OCL from the owning source first, with the explicit base-game fallback only. The Weapon save transfer writes the source ID in version 4 and restores the template by (name, source ID); older versions retain the legacy name-only path. Projectile-stream and laser ThingTemplates are resolved from the owning weapon source. DumbProjectileBehavior restores its detonation weapon using the projectile ThingTemplate's source ID.

The OCL store uses a source-qualified registry; its nuggets inherit the OCL source ID and use it for transport/container/payload/object/particle references and nested fire-weapon references. FXList definitions likewise use a source-qualified registry; each FX nugget inherits the list's source ID, and the inspected tracer, ray-effect, particle-system and audio-event paths preserve that identity. The hard-coded GenericDebris template remains an intentional shared base-game helper, not a mod-declared dependency. This pass was an audit of existing implementation and did not add new runtime code. It does not prove all projectile behavior modules or every asset class are isolated; additional call-site audits, a native build, save/load validation, and mixed-mod Skirmish testing are still required.


Additional projectile save/load fixes: both Generals and GeneralsMD now restore MissileAIUpdate's detonation WeaponTemplate and exhaust ParticleSystemTemplate using the owning projectile object's ThingTemplate source ID, with an explicit base-game fallback and no sibling-mod fallback. Both NeutronMissileUpdate implementations restore their exhaust ParticleSystemTemplate the same way. Existing transfer versions and serialized fields are unchanged; the source is derived from the already-restored owning object template, so no save-format bump is required. These changes were source-edited and committed, but have not yet been compiled or exercised through an actual save/load cycle.


## N-way dependency-closure regression coverage

Added a three-source fixture to `FusionFactionDependencyPlanTest`: AlphaMod, BravoMod and CharlieMod each define a faction and a different `SharedCommandCenter` body under the same INI name. The test asserts that all three faction plans remain independently closed and that each resolves the shared name within its own mod-folder namespace. This directly guards the N-way requirement; it is a test addition only. The test has not been executed in this environment, and it does not prove native runtime isolation or a playable mixed-mod match.

## Continuation — trace the audio asset boundary

A source-context audit followed Fusion audio definitions from INI parsing into playback filename generation. `AudioEventInfo` records are stored under a composite source-qualified key, and `AudioEventRTS` carries the Fusion source ID when copied. `AudioManager::getInfoForAudioEvent` resolves the event definition using that source ID, with the explicit base-game fallback.

The audit also confirms that this is not yet end-to-end audio asset isolation: `AudioEventRTS::generateFilename` builds a normal shared virtual path from the event's filename/folder settings, and its localization probe calls the global `TheFileSystem->doesFileExist(...)`. The music-availability scan likewise checks generated paths through the global filesystem. These checks do not select the originating mod folder, so same-relative-path audio files can still be resolved from whichever archive wins the global virtual-file priority. No change was made to audio playback in this pass because the actual backend file-open/cache path must be traced before changing its ownership and lifetime semantics.

Files inspected:
- `Core/GameEngine/Source/Common/INI/INIAudioEventInfo.cpp`
- `Core/GameEngine/Source/Common/Audio/GameAudio.cpp`
- `Core/GameEngine/Source/Common/Audio/AudioEventRTS.cpp`
- `Core/GameEngine/Include/Common/AudioEventRTS.h`

Next audio task: trace the device/backend path from `AudioEventRTS::getFilename()` to the actual sample/stream open and cache operation, then pass source identity into that operation and test duplicate relative filenames across two selected mod folders. Also cover attack/decay samples and localized variants. This pass is source inspection only; no native build, audio playback test, Android build, or mixed-mod Skirmish was run.

Follow-up dispatch trace: `SoundManager::addAudioEvent` only queues an `AudioRequest`; the common `SoundManager::getFilenameForPlayFromAudioEvent` implementation returns an empty string. Therefore the final file-open path is not in this common implementation and must be located in the platform-specific sound backend/override before source-aware audio routing can be safely added. Do not route audio by changing only `AudioEventRTS::generateFilename`: that would still leave the global localized-file probe and backend cache identity unresolved.

## Audio backend audit correction — OpenAL is already source-aware

A deeper device-layer inspection found that the earlier audio note above stopped too early and must not be read as saying the Android OpenAL path is still globally routed. The Android OpenAL implementation already contains source-aware handling:

- `OpenALAudioFileCache::getBufferForFile` extracts the owning mod folder from the event's Fusion source ID, resolves the file with `getFileInstanceForMod`, and opens it using that exact file instance.
- Its cache key includes both the full Fusion source identity and the relative filename, preventing two selected mods with the same audio filename from sharing one decoded buffer.
- The OpenAL streaming path in `OpenALAudioManager::playAudioEvent` also resolves and opens the stream through the event's source folder.
- Attack, sound, and decay portions use the same source-qualified cache path.

This means the Android/OpenAL audio path has meaningful source isolation already implemented in the device layer. The global `TheFileSystem->doesFileExist` check in filename generation remains a separate localization/availability concern and should be checked for incorrect cross-mod fallback; it does not negate the exact-source open performed by the OpenAL backend.

A remaining cross-backend gap was found in the legacy Miles implementation: `AudioFileCache::openFile` still keys its cache only by relative filename and calls the global `TheFileSystem->openFile`. This can collide across mods if Fusion events are routed through Miles. It is not evidence of an Android/OpenAL failure, but it should be fixed or explicitly excluded by the supported-platform matrix before claiming cross-platform parity.

Files inspected:
- `Core/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioCache.cpp`
- `Core/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioManager.cpp`
- `Core/GameEngineDevice/Source/MilesAudioDevice/MilesAudioManager.cpp`
- `Core/GameEngineDevice/Include/MilesAudioDevice/MilesAudioManager.h`

No source code was changed in this audit pass. Native builds, Android builds, cache collision tests, and actual audio playback with two mods were not run. Next: add focused regression coverage for same-named audio files in two mod folders on OpenAL, inspect localized filename selection, and decide the Miles compatibility policy.

## Audio music-availability source-context fix

`AudioManager::isMusicAlreadyLoaded` now copies each Fusion music definition's source ID onto its temporary `AudioEventRTS` before calling `generateFilename()`. This is important because `AudioEventRTS::adjustForLocalization` intentionally skips the legacy global localization probe for source-qualified events: without the source ID, a localized track in another selected mod could change the generated path before the later exact-source existence check, causing a false negative for a valid non-localized track in the owning mod.

The availability scan still resolves the resulting filename with `getFileInstanceForMod` and checks existence through that exact source instance. This is a targeted correctness fix; it does not add source-local localized-track selection. Fusion events currently retain their non-localized path unless a future source-aware localization resolver is implemented.

Changed:
- `Core/GameEngine/Source/Common/Audio/GameAudio.cpp`

Commit: `2bc34e300f0115e09b9bf171b71f7d6faa10781b`

Verification: source diff inspection only. No native build, Android build, automated test, or mixed-mod audio playback test was run.

## Additional audio event fallback audit

A further call-chain check found a separate unresolved edge case: `AudioManager::getInfoForAudioEvent` calls `findAudioEventInfo(name, sourceId, TRUE)`, which permits a base-game definition when a Fusion source has no same-named local definition. However, `AudioEventRTS::getAudioEventInfo` subsequently requires the cached definition's source ID to equal the event source ID exactly. A base definition has an empty source ID, so the accessor invalidates it for a Fusion event. Consequently, the apparent base fallback is not actually usable through this path.

This was not changed in this pass. Correctly supporting base-audio fallback requires separating the source that owns the event definition from the source that owns the resolved audio asset; simply relaxing the equality check would leave OpenAL routing the base definition's filename into the mod's exact archive. Until that ownership split is designed and tested, treat source-local Fusion audio definitions as required for reliable playback rather than claiming base-audio fallback works.

Files inspected:
- `Core/GameEngine/Source/Common/Audio/GameAudio.cpp`
- `Core/GameEngine/Source/Common/Audio/AudioEventRTS.cpp`
- `Core/GameEngine/Source/Common/INI/INIAudioEventInfo.cpp`

Verification: call-chain source inspection only; no runtime audio test.

## W3D model and texture source-isolation audit

### Runtime source propagation update

The W3D file factory now carries the owning Fusion source folder in each GameFileClass. W3D/TGA/DDS file probes resolve loose files inside that source folder first, then select an archive belonging to that same mod folder; the chosen FileInstance is retained and passed to openFile. The TGA/DDS cross-extension retry now uses the same source-qualified resolver instead of the global filesystem. Empty source IDs retain legacy global behavior.

W3DModelDraw now binds the owning ThingTemplate source while creating models and while entering the source-dependent animation/preload paths: model-state changes, animation selection, animation-frame changes, weather/time validation, projectile launch-offset validation, pristine-bone validation, and asset preloading. The source scope is nested and restores the previous context when each operation exits.

Commits:
- `97f4e7b4b3d5653c1efa43118f7db555746a2925` — source-bound W3D file requests.
- `829a95b0feaccb61cb0c621f4a07f4c6a8082d94` — W3D model call-site correction.
- `52646a768242ea35111c657f8369c1288277145c` — animation/preload source propagation and source-qualified TGA/DDS fallback.

### Implementation update — source-aware regular texture cache and worker loading

The file-source context is now owned by the common FileFactory layer as a nested, thread-local scope. W3DFileSystem delegates its scoped source to that context, and every GameFileClass created by the W3D factory receives the current source identity.

Regular W3D textures now retain their source ID. W3DAssetManager::Get_Texture uses a composite cache key (`sourceId::lowercaseTextureName`) for Fusion sources while preserving the original texture filename/full path for the loader. Recolored texture variants inherit their source and use the same source-qualified cache identity. TextureHash cleanup removes entries by their cache key rather than by the visible texture name. Texture load tasks restore the texture's source context during Begin_Load, background Load, Finish_Load and thumbnail loading, so file requests on the texture worker no longer depend on a model's earlier stack scope.

Commit: `f804c37d14df95880af4c84acf3b90536efcc2a1` — carries Fusion source identity into asynchronous texture loads. Follow-up: `ccf359a5eb1bd11b8fd038fa2e9c67f816cfb25e` — preserves the U8V8 bump-map mip-level rule in the new cache path.

This closes the regular TGA/DDS texture-cache collision path at source level, but it is not full W3D isolation. Cube/volume texture types still use the legacy base cache. Model prototypes, HAnim and HTree caches are still global and can collide when selected mods contain identical names. Source-aware loading of nested material references and explicit base-game fallback still need validation.

### Remaining blockers — do not treat W3D isolation as complete

1. Namespace W3D prototype cache keys by source while preserving the original internal W3D object names; allow only explicit base-game fallback, never sibling-mod fallback.
2. Namespace HAnim and HTree cache keys by source and propagate source identity into all animation/hierarchy lookups.
3. Carry source identity through cube/volume texture constructors and any other texture asset types still using the base cache.
4. Audit nested W3D material references and ensure every model, animation, hierarchy and texture request inherits the owning ThingTemplate source.
5. Add regression tests using two mod archives with identical W3D, TGA/DDS and animation names but different contents; then build the native Android target and run mixed-mod Skirmish tests. No native build, Android build, cache-collision test or in-game validation has yet been run.


### Implementation update — source-bound W3D file requests

The first runtime implementation slice is now in the W3D file factory. GameFileClass carries the owning Fusion source folder and resolves W3D/TGA/DDS requests against loose files in that folder or archives belonging to that folder via FileSystem::getFileInstanceForMod. The exact selected archive instance is retained and used when the file is opened. Empty source IDs preserve the legacy global lookup. W3DFileSystem::ScopedSource binds the source during the primary W3DModelDraw model-creation path in setModelState. A missing source-local file does not silently fall through to a sibling mod or the merged global archive view.

This is deliberately a first slice, not a completed asset-isolation claim: W3D prototype/texture/animation cache keys are still global; nested animation and texture load call sites still need source propagation; explicit retail/base-game fallback policy is not yet implemented. No build or runtime test has been run for this change.


Historical initial audit note (written before the source-aware file-factory and regular-texture changes above): the original gap was that W3D file requests and all W3D caches used global names. The file-factory and regular texture parts have since been addressed as described above; prototype, HAnim, HTree and cube/volume texture cache isolation remain outstanding.

 `W3DModelDraw` obtains render objects and animations from the single global `W3DDisplay::m_assetManager` using only the model/animation name. The W3D asset manager's prototype and texture caches are shared and keyed by asset names, without a Fusion source component.

`W3DFileSystem::GameFileClass::Set_Name` checks localized and normal paths through the merged global `TheFileSystem->doesFileExist(...)`; `GameFileClass::Open` later opens through global `TheFileSystem->openFile(...)`. `W3DFileSystem::Get_File` creates a `GameFileClass` without any source identity. The same applies to W3D models and image textures (`.tga`/`.dds`). Consequently, identical relative model/texture names from different selected mods can resolve to whichever global archive entry wins, and already-cached prototypes/textures can be reused across sources.

The owning source is available higher in the game object chain: `ThingTemplate::getSourceId()` returns the Fusion source identity, and `W3DModelDraw` has access to its owning Drawable/Thing. But the inspected W3D asset-manager API (`Create_Render_Obj`, `Get_HAnim`, `Get_Texture`) accepts names without source identity. The file factory and asset caches therefore need a coordinated source-aware design; changing only `W3DModelDraw` to prepend a path or wrapping one global file lookup would be incomplete and risks breaking W3D internal references, texture references, animation loads, and cache lifetime.

Inspected files:
- `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DFileSystem.cpp`
- `GeneralsMD/Code/GameEngineDevice/Include/W3DDevice/GameClient/W3DFileSystem.h`
- `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`
- `GeneralsMD/Code/GameEngineDevice/Include/W3DDevice/GameClient/W3DAssetManager.h`
- `Core/GameEngineDevice/Source/W3DDevice/GameClient/Drawable/Draw/W3DModelDraw.cpp`
- `Core/GameEngineDevice/Include/W3DDevice/GameClient/Module/W3DModelDraw.h`
- `GeneralsMD/Code/GameEngine/Include/Common/ThingTemplate.h`

Next implementation work: define source-aware W3D file requests and source-qualified prototype/texture/animation cache identity, then trace nested W3D material texture references and load-on-demand paths. Keep explicit base-game fallback separate from sibling-mod lookup. No code change was made in this audit because the global W3D cache and file-factory ownership must be handled together.

Verification: source inspection only. No native build, Android build, W3D asset load test, duplicate-name collision test, or mixed-mod Skirmish was run.

### Mobile faction source propagation (2026-12-26)

The `GeneralsMD` mobile engine now has source-isolated PlayerTemplate parsing and a stable combined faction selector: base-game factions retain their legacy enumeration, while Fusion-owned factions are appended in deterministic order. Legacy name-only lookups are restricted to base-game templates; source-qualified lookups resolve the requested mod first and can explicitly fall back to base-game definitions without ever selecting a sibling mod's template.

Skirmish preferences persist faction name + source ID alongside the legacy numeric index. GameSlot captures the source identity from the combined selector, and Skirmish snapshot versions now serialize current/original faction source IDs (Generals v3, Online v5); older snapshots load with empty source fields. The actual slot-to-player conversion in `GameLogic::startNewGame` now uses the combined selector index and writes `playerFusionSource` into the runtime player dictionary. Player initialization and Skirmish/civilian/AI matching use source-qualified faction resolution. `SidesList::addPlayerByTemplate` also accepts an optional source identity.

Files changed:
- GeneralsMD/Code/GameEngine/Include/Common/PlayerTemplate.h
- GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp
- GeneralsMD/Code/GameEngine/Source/Common/RTS/Player.cpp
- GeneralsMD/Code/GameEngine/Include/Common/WellKnownKeys.h
- GeneralsMD/Code/GameEngine/Include/GameLogic/SidesList.h
- GeneralsMD/Code/GameEngine/Source/GameLogic/Map/SidesList.cpp
- GeneralsMD/Code/GameEngine/Source/GameLogic/System/GameLogic.cpp
- GeneralsMD/Code/GameEngine/Source/GameClient/GUI/GUICallbacks/Menus/SkirmishGameOptionsMenu.cpp
- Core/GameEngine/Include/GameNetwork/GameInfo.h
- Core/GameEngine/Source/GameNetwork/GameInfo.cpp

Remaining: verify `PopulatePlayerTemplateComboBox` and every LAN/online slot protocol caller use the combined selector consistently; current textual network slot protocol sends the numeric index and therefore requires identical deterministic Fusion mod selection/order across peers. Confirm mod-owned map Skirmish side dictionaries carry `playerFusionSource`. Upgrade clone/mask semantics and SpecialPower runtime call sites remain under audit.

Verification is source-level only. Native/Android builds, multiplayer lockstep, legacy-map compatibility, and mixed-mod runtime tests have not been run.


### Skirmish faction selector wiring and snapshot compatibility (2026-12-26)

The shared faction combo helper now supports an explicit Fusion mode. The Skirmish menu opts in and displays source-distinct Fusion factions alongside base-game factions; existing LAN/WOL callers retain legacy-only behavior by default. Fusion entries with the same Side string from different source IDs remain separate and show their source name. Skirmish preferences restore by faction name + source before using the legacy numeric index fallback.

The final Skirmish AI/civilian side matcher now checks source identity as well as Side. A snapshot compatibility review also separated Generals version 3 (the new source-ID fields only) from the pre-existing Online superweapon/start-cash block, which remains at Generals v4 / Online v3 or later.

Additional files changed:
- GeneralsMD/Code/GameEngine/Include/GameNetwork/GUIUtil.h
- GeneralsMD/Code/GameEngine/Source/GameNetwork/GUIUtil.cpp

Remaining: the LAN/GameSpy textual slot protocol still carries numeric faction indices only and requires peers to use the same deterministic Fusion mod selection/order. Mod-owned map Skirmish-side dictionaries need an end-to-end check for source tagging. Native/Android build, multiplayer lockstep, legacy save/map compatibility, and mixed-mod runtime tests remain unverified.


### LAN/GameSpy faction-source transport follow-up (2026-12-26)

The textual GameInfo slot protocol now carries an optional `FS=` extension after the unchanged legacy `S=` slot list. Each entry binds a slot number to its percent-encoded stable Fusion source identity. The parser applies these entries after the legacy slot list is decoded, validates the slot number and occupied state, and leaves source IDs empty when the extension is absent. This preserves the old slot record layout and allows older parsers to ignore the additional key.

The source field now uses the single declared `playerFusionSource` well-known Dict key consistently in `GameLogic::startNewGame`, `Player::initFromDict`, and `SidesList::addPlayerByTemplate`.

Commits:
- `a2a5f30ca90b547f29f07e6abff31d2bac9564f8` — add the optional LAN/GameSpy `FS=` source extension.
- `1738c86faf6153e943415de48be76c9e97825ddf` — use the canonical player source Dict key in the slot-to-player conversion.
- `be851a7fa76018de02669904302c91b564b7001b` and `a13fb438640f1403a98f509ddac53174fbb23f7a` — use the declared well-known key in SidesList and Player runtime lookup.
- `ffe865bd89bcebcd9e9b0feda85bc04c7a6ffff5` — validate optional source-slot entries before applying them.

Remaining: confirm the source identity is identical on every peer through the Fusion mod-selection/load plan; verify source IDs on map-authored Skirmish-side dictionaries; inspect GameSpy/WOL framing and LAN packet-size limits with the added extension. No native or Android build, multiplayer lockstep, legacy replay, or mixed-mod runtime test has been run.


### Skirmish script fallback for mod-owned factions (2026-12-26)

Map-authored Skirmish side dictionaries commonly have no Fusion source field. The runtime matcher now prefers an exact source-owned Skirmish template, but may use a source-less base-game side as a generic script-side fallback when the selected faction belongs to a Fusion source. It does not accept a side explicitly tagged to a different mod. This applies to Skirmish-side detection, the human player's Civilian script lookup, and the AI script lookup.

Commit: `d8777ef3a10e5776e8f5060fac20c73585f69b53` — source-safe base-map Skirmish script fallback.

Remaining: verify this fallback against mods that ship their own source-specific SkirmishScripts and maps; inspect whether their side dictionaries need explicit source tags. No build or gameplay test has been run.


### Upgrade and SpecialPower source-resolution follow-up (2026-12-26)

Upgrade templates already allocate a unique UpgradeMask bit for every source-owned copy. A source-owned upgrade clones the same-name base template when available, otherwise the source-aware DefaultUpgrade (with base fallback), then receives its own mask. Player snapshot version 9 carries each upgrade instance's source ID; `INI::parseUpgradeTemplate` resolves references in the current INI source; `GrantUpgradeCreate` and object-granted upgrades now resolve through the owning ThingTemplate source. Player snapshot restore already uses the saved source ID.

The SpecialPower runtime references are stored as template pointers during INI parsing. `INI::parseSpecialPowerTemplate` already resolves the current source first, then base-game. The audit found a creation-path defect: ordinary non-override Fusion SpecialPower definitions were copied from the base DefaultSpecialPower but were not tagged with their source ID, and the default lookup did not prefer a source-local DefaultSpecialPower. This is now corrected: ordinary Fusion definitions resolve source-aware defaults and set their own Fusion source identity before entering the store.

Commits:
- `f83cc0c6013124936815ac2ecb3a3fef6b567425` — resolve object-granted upgrades using the owning ThingTemplate source.
- `eb614174bcc3b4cd7871e4e841323c7cd28ffbf8` — tag ordinary Fusion SpecialPower definitions and resolve source-aware defaults.

Remaining: audit all object upgrade grant and special-power call sites beyond the inspected paths; verify upgrade mask uniqueness under the full mod load order; test same-named upgrades and SpecialPowers across two mods and the base game. No native/Android build or runtime test has been run.


A further runtime caller was found in `UpgradeDie::onDie`: the producer now resolves the upgrade name using the producer ThingTemplate's Fusion source, so same-named upgrades from sibling mods are not confused when a spawned object dies. This closes another name-only upgrade path alongside `Object::initFromProperties`, `GrantUpgradeCreate`, and player snapshot restoration.

Commit: `85361bd1ca6b5405f961d46430d4fdb1bf073f7d` — source-aware UpgradeDie lookup.


### AI and script source-context continuation (2026-12-26)

The next source-context pass migrated the most important AI and script call sites in both engine trees. AI build/rebuild plans, team-prototype unit templates, AI base-defense plans and stored AI thing templates now resolve through the controlling Player's Fusion source. Team beacon cleanup uses the faction's source. Script-spawned reinforcement and team units use the controlling player's source; object-bound boobytraps, command sets and named SpecialPowers use the owning unit's source. Team command-button actions and Skirmish SpecialPower actions/conditions now use the controlling/selected player's source. Script conditions that test a ThingTemplate also use the selected player's source.

Changed in both `Generals` and `GeneralsMD`:
- `Code/GameEngine/Source/GameLogic/AI/AIPlayer.cpp`
- `Code/GameEngine/Source/GameLogic/AI/AISkirmishPlayer.cpp`
- `Code/GameEngine/Source/Common/RTS/Team.cpp`
- `Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`
- `Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptConditions.cpp`

The source-less map-script boundary remains: global map scripts without a current player or owning object/team still use legacy/base lookup. Desktop Generals Add/RemoveCommandBarButton parity also remains to be checked against the Android GeneralsMD implementation. This update records a source-level code change only; no native compile, Android build, JUnit execution, or mixed-mod gameplay test has been completed.


### Script target-filter continuation (2026-12-26)

A follow-up migrated additional script paths: object-bound boobytrap and target-filter templates use the acting object's source; team target filters and team command-button variants use the controlling player's source; buildable-status overrides use the current script player source when available. The Android GeneralsMD Add/RemoveCommandBarButton path already uses source-qualified lookups and source-qualified ControlBar overrides. The desktop Generals counterpart remains a parity gap because its current GameLogic override API is still unqualified. Global map scripts with no current player/team/object remain a known source-context boundary.

No native/Android build, JUnit execution, or in-game script test has been completed.


### Zero Hour faction-source network extension enabled (2026-12-26)

Fixed a target guard that had left the optional `FS=` faction-source extension active only for original Generals. It is now serialized and parsed for Zero Hour as well, which is the Android Fusion target. The legacy `S=` slot layout and the Generals/Zero Hour-specific main option headers remain unchanged. `FS=` is appended after the slot list, parsed after slot occupancy is known, and source tokens are percent-decoded with slot validation.

Changed: `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`.

Source inspection only. LAN/GameSpy round-trip, old/new peer interoperability, maximum source-ID packet sizing, native build and Android build remain unverified.


### Script execution source-context preservation (2026-12-26)

Fixed both engine variants so object scripts inherit the controlling player's Fusion source, nested subroutines without an explicit team preserve their caller's player, and direct script-action execution without a team does not erase the enclosing source context. Explicit team context still takes precedence. This makes the existing current-script-player source-aware lookups effective for object-owned scripts and nested calls.

Changed: both Generals and GeneralsMD `ScriptEngine.cpp`.

Source inspection only; no script runtime test, native/Android build, or mixed-mod match has been run. Global map scripts with no owning player/team/object still need a source ID supplied by the map/script loading path.


### Faction-specific AI data isolation (2026-12-26)

Fixed a deeper AI collision: faction `SideInfo` and `SkirmishBuildList` registries were keyed only by Side text. They now also store the defining Fusion source ID, parsing/override cloning preserves that ID, and AIPlayer/AISkirmishPlayer select the record by both Side and the player's source. Same-named Side labels in two mods can now keep separate AI build lists and faction-specific gatherer/skill/base-defense settings.

Changed in both Generals and GeneralsMD: `AI.h`, `AI.cpp`, `AIPlayer.cpp`, and `AISkirmishPlayer.cpp`.

This earlier shared-scalar limitation was subsequently addressed by the source-specific global AI settings section below: both engines now keep per-Fusion-source `TAiData` snapshots. Native/Android build and AI runtime validation are still pending.


### AI base-data fallback policy (2026-12-26)

Added centralized AI lookup helpers that resolve faction SideInfo and SkirmishBuildList from the exact selected source first, then fall back only to the untagged base-game record. Sibling mod records are never fallback candidates. This preserves shared base AI defaults for mods that do not ship their own SideInfo/build list while ensuring a mod-local record always wins over a same-named base record.

Changed in both engine variants: `AI.h`, `AI.cpp`, `AIPlayer.cpp`, and `AISkirmishPlayer.cpp`. Source inspection only; compile and AI gameplay tests remain outstanding.


### LAN packet-size fail-safe (2026-12-26)

Added a safety guard for the optional `FS=` extension: a negative remaining player-name budget is clamped to zero to prevent the legacy trimming loop from running forever, and an options string that still exceeds the LAN packet limit is rejected with an empty result rather than passed to the fixed-size network buffer. This is a fail-closed safeguard, not a packet round-trip test.

Changed: `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`. Stress testing and LAN/GameSpy interoperability remain unverified.


### Desktop ControlBar override parity restored (2026-12-26)

The desktop Generals engine now matches the Android GeneralsMD source-aware Add/RemoveCommandBarButton path. It has source-qualified ControlBar override keys and APIs, retains legacy base-game override/save-key behavior, restores saved CommandButtons through their source namespace, and resolves script actions using the current script player's source. The previously noted desktop parity blocker is closed at source level.

Changed: Generals `GameLogic.h`, `GameLogic.cpp`, and `ScriptActions.cpp`. Compile, save/load and in-game UI validation remain outstanding.


### GeneralsMD ScriptEngine source API parity

Added the missing `ScriptEngine::getCurrentFusionSourceId() const` implementation to GeneralsMD, matching desktop Generals. The method returns the current player's source, then the calling object's source, then the controlling team's source, otherwise base/empty. This fixes a declaration/definition mismatch found during parity inspection. Build/link verification is still pending.


### W3D scaled/recolored model source context

Fixed both engine variants so scaled/HSV-recolored W3D model creation enters the prototype's Fusion source namespace before cloning and uniquing its mesh/material data. The scope also covers nested texture lookups and derived-prototype registration. This closes a source-context gap in a path that ordinary model creation had already handled.

Changed: both `W3DAssetManager.cpp` files. Shared W3D prototype, texture, HAnim and HTree caches were inspected and already carry source-qualified keys with base-only fallback. Runtime visual validation and builds remain outstanding.


### Scaled W3D base fallback parity

Desktop Generals scaled/HSV model creation now matches GeneralsMD: if the active mod has no prototype, it may use the untagged base-game prototype, never a sibling mod's prototype. The creation scope follows the selected prototype's actual source.

Changed: desktop `W3DAssetManager.cpp`. Build and rendering tests remain outstanding.


### LAN source extension input validation

The receiver now rejects duplicate `FS=` entries for the same slot and source tokens that decode to an empty ID. The sender's existing packet-length reservation and overflow refusal were reviewed and retained. Runtime network compatibility still needs testing.


### Source-specific global AI settings

Both desktop Generals and GeneralsMD now maintain per-Fusion-source `TAiData` snapshots. Each mod inherits its own previous AI definitions or base-game defaults, never another selected mod's last-loaded scalar tuning. Player AI, unit AI, guards, targeting/vision and group formation use the owning faction/unit source. SideInfo and SkirmishBuildList lookup now selects the corresponding source snapshot. Source identity participates in AI CRC. Source inspection is complete for the audited call sites; build, replay/CRC and mixed-mod runtime validation remain pending.


### Script source lookup and priority snapshot parity

AttackPriorityInfo snapshot format is now v3: v2 already carries each referenced ThingTemplate's Fusion source ID, and v3 adds the named set's own source ID. v1 and v2 layouts remain readable. Script-driven priority assignment, cameo flashing and team target searches use the active player/object/team source instead of name-only cross-mod lookup. Desktop Generals team target lookup now matches GeneralsMD. Runtime script and save compatibility tests remain pending.


### Source-qualified script ObjectTypes lists

Mutable script object-type lists now have source IDs, v2 snapshot persistence, source-aware lookup and source-aware ThingTemplate resolution. Mod mutations clone base lists before changing them, avoiding changes to base or sibling mod lists. List contents and source identity participate in CRC. Build and save/network tests remain pending.


### Source-qualified named attack-priority sets

Named attack-priority sets now have source IDs, source-aware lookup, copy-on-write inheritance from base sets and source-aware ThingTemplate entries. Team prototypes persist the set source; AIUpdate restores it from the owning unit's source. AttackPriorityInfo and TeamPrototype snapshot versions were advanced with legacy-version read support. Build, save/load and mixed-mod AI tests remain pending.


### LAN faction selector parity

LAN player-template combo boxes now opt into the same combined base-plus-Fusion faction list as Skirmish in both Generals and GeneralsMD. Selecting a combined index uses `GameSlot::setPlayerTemplate`, which records the selected template's source ID; the existing `FS=` packet extension then transmits it. Runtime lobby and network tests remain pending.


### Source-qualified script object-count history

`PlayerLostObjectType` now keeps its prior-count cache per player, list/type name and Fusion source. Base counters retain legacy keys; old save keys remain readable as base history. This prevents same-named mod lists from sharing a lost-object baseline. Runtime and save tests remain pending.


### ObjectReskin base fallback

Fusion ObjectReskin now resolves its source template in the current mod namespace first, then the base-game namespace. It no longer rejects legitimate reskins of base objects and cannot select a sibling mod's same-named template. Runtime ObjectReskin tests remain pending.


### Deterministic attack-priority CRC

Attack-priority CRC no longer iterates the pointer-keyed ThingTemplate map directly. It hashes entries in stable order using source ID and template name, avoiding process-specific pointer ordering. Two-client runtime CRC verification remains pending.


### AI source lookup call-site sweep

The remaining global AI setting reads in object initialization (`m_enableRepulsors`) and player-type selection (`m_forceSkirmishAI`) now use the owning object's/player's Fusion source. Targeted source scans across AI, Object, Object/Update and Common/RTS found no remaining no-argument `TheAI->getAiData()` calls. Full compile/runtime verification is still pending.


### Owning-faction source in script target selection

Script target selection and relevant booby-trap actions now resolve target definitions from the controlling faction source even when the caller is a base-game fallback unit. GeneralsMD object-type list lookups are source-qualified. Desktop Generals nearest-target lookup follows the same rule. Runtime tests remain pending.


### Runtime upgrade and script target source follow-up

Desktop runtime upgrade grants now resolve source-aware UpgradeTemplates. Script context and nearest-target actions use the controlling faction source, including for base-game fallback units. GeneralsMD ObjectTypes target lists are source-qualified. Build and runtime verification remain pending.


### Runtime upgrade source selection

GrantUpgradeCreate, UpgradeDie, ObjectGrantUpgrade properties and the script `UnitReceiveUpgrade` action now prefer the owning player's non-empty Fusion source, falling back to the unit/producer template source. UpgradeCenter then resolves exact source followed by base only. This lets base-game units owned by a mod faction receive that faction's upgrade definition without selecting a sibling mod's upgrade. Build and runtime tests remain pending.


### Script target-list namespace correction

GeneralsMD team target-list actions now use the team's controlling faction source rather than an unrelated unit variable. Both engine script-context resolvers prefer non-empty faction source IDs, so neutral/base context cannot mask a mod-owned unit/team source. Build and runtime verification remain pending.


### Team-scoped script target-list source correction

GeneralsMD team nearest-target and team command-button nearest-object actions now resolve ObjectTypes lists using the controlling team's source ID. Unit-level target selection remains tied to the unit owner. Runtime/build validation remains pending.


### Legacy TeamPrototype save compatibility

TeamPrototype loading clears both attack-priority name and source metadata when reading older snapshot versions that do not contain those fields. This avoids stale source identity on reused prototypes. Runtime old-save loading still needs validation.


### ThingTemplate override inheritance isolation

Partial Fusion overrides of base-game ThingTemplates now begin from a private copy of the base template's final values in both engine variants. The copied override chain is detached before applying source-specific INI fields, preventing cross-source mutation while preserving expected base properties. Full mod-owned definitions and same-source override chains retain their existing behavior. Build/runtime validation is pending.


### ThingTemplate default and ObjectReskin chain isolation

New source-owned ThingTemplates now copy effective final DefaultThingTemplate values and detach from the default override chain. ObjectReskin copies effective final values from the source-aware resolved template, retaining the destination's identity/source. Both changes are mirrored in Generals and GeneralsMD. Build and runtime verification remain pending.


### ObjectReskin lifecycle fix

ObjectReskin copies now restore the destination's independent Overridable state after copying final source values. Temporary overrides are explicitly re-marked for cleanup during ThingFactory::reset() in both Generals and GeneralsMD. Runtime reset/reload tests and builds remain pending.

### Stable Fusion faction identity in LAN/GameSpy options (2026-12-27)

The optional `FS` slot extension previously transmitted only `slot,sourceId`. The legacy slot payload still carries a peer-local numeric PlayerTemplate index, so peers that enumerate the same selected mods in different orders could resolve that index to a different faction even though the source ID was correct.

The extension now transmits `slot,sourceId,factionName`. The sender verifies that the selected index currently resolves to a PlayerTemplate owned by the slot's recorded source; stale index/source pairs are rejected instead of advertised. A receiver that gets the new third field resolves the faction by the stable `(sourceId, factionName)` pair and replaces the peer-local numeric index before accepting the slot. The two-field form remains readable for compatibility with earlier Fusion builds, but it still relies on matching selector order and should not be used as proof of cross-version multiplayer compatibility.

File changed:
- `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`

Commit: `39e72b96353e60aed247cfceed303cc1b7a2f50c`

Verification: source-level inspection only. Network packet-size behavior, mixed-version interoperability, peer load-plan agreement, native compilation, Android build, and multiplayer lockstep remain untested.



### W3D namespace correction — HTree base dependency fallback (2026-12-27)

Compared the Android Zero Hour HTree lookup against the source-qualified runtime design. The Fusion path correctly checks the selected mod's cache key first, but the latest change had removed the fallback to the unqualified base-game hierarchy key. That made a mod-owned model unable to use a hierarchy that exists only in the base game, even though the sibling mods remain isolated under their own source-qualified keys.

Restored the intended resolution order in `GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/htreemgr.cpp`:
1. Exact selected-mod hierarchy key.
2. Unqualified base-game hierarchy key only.
3. Never search another selected mod's key.

Commit: `4658e1e61a8a31d6a6cb1e608be5d3ddd9832aa6`.

Verification: source-level review only. No compile or W3D runtime test has yet validated this fallback. The prior Android workflow run `52081665465` targeted commit `24b92c2`; it must not be treated as validation of this new commit.

### Continuation audit — archive source routing

Inspected the current managed-mod archive implementation and its FileSystem/INI call paths. Source-tagged INI directory enumeration uses the selected mod's isolated archive tree; single-file existence checks and `prepFile()` use the same source-local tree; source-qualified reads do not use the merged sibling-mod view. The archive resolver normalizes slash styles and checks a folder boundary when assigning archives to each managed-mod root. Loose files are deliberately excluded from the mod-owned tree and remain global overrides for legacy unqualified reads.

Still unverified: archive priority among multiple BIG files in one mod folder, duplicate relative paths across sibling mods, path-case behavior, loose-file precedence expectations, missing-file behavior, and all startup INI entry points. Add runtime or focused native tests before treating the archive layer as proven. No test was run as part of this audit.


### Direction correction — Reforged is the implementation source (2026-12-27)

The requested implementation rule is explicit: do not invent a separate Fusion architecture. Port the mechanisms that already exist in CnCGeneralsZH-Reforged, adapting only platform-specific details required by the Android port.

Direct source comparison confirms the central Reforged design is broader than the current Android source-qualified registries:

- `ArchiveFileSystem::loadMods()` + `keepModsApart()` + `addModArchive()` build one isolated archive root per mod. Retail remains the shared/default root.
- `ArchiveFileSystem::focusedRoot()`, `inFocus()`, and `FileSystem::setFocus()` select the active mod's complete file view. `FILE_FOCUS_RETAIL` and mod focus also govern loose-file layers.
- `FileSystem::modLayers()`, `modFolderFile()`, and `splitModName()` implement mod folders, patches, and explicit `M<n>~` source paths.
- `PlayerTemplate::m_modIndex` is the source identity model for faction definitions.
- `SidesList::loadModSkirmishScripts()`, `renameModMapNames()`, and `ModScriptNames` handle mod-owned Skirmish scripts, map sides, teams, build lists and script references through the same namespace model.

The current Android branch instead has a managed-mod folder-root implementation, source-tagged INI loading, and many individually source-qualified runtime registries. These changes are not automatically equivalent to Reforged's focus/namespace architecture. They must be audited and reconciled against the reference implementation before being described as complete. The target is behavior parity, not preserving custom additions merely because they already exist.

The assistant's previous HTree fallback edit was not supported by the Reforged implementation (whose HTree lookup is not modified in that way). That edit was reverted in commit `cdd502c5ab5d6918b593059a0987e333f934b425`. No further HTree behavior change should be made without a direct Reforged counterpart and a documented Android-specific reason.

Reference files inspected:
- Reforged `GeneralsMD/Code/GameEngine/Source/Common/System/ArchiveFileSystem.cpp`
- Reforged `GeneralsMD/Code/GameEngine/Source/Common/System/FileSystem.cpp`
- Reforged `GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp`
- Reforged `GeneralsMD/Code/GameEngine/Source/GameLogic/Map/SidesList.cpp`

Next implementation sequence must follow these reference files in order: first port the archive-root/focus model into the Android ArchiveFileSystem/FileSystem without losing Android managed-mod discovery and patch paths; then align PlayerTemplate identity to Reforged's mod-index model; then port the full SidesList script/map/team namespace logic. After that, audit the remaining runtime registries and resource loaders against Reforged call sites. Each change must cite its exact Reforged counterpart and record only actual verification.


### Reforged file-focus foundation ported to Android (2026-12-27)

Ported the first runtime part of Reforged's FILE_FOCUS design into the Android filesystem, while retaining the launcher's managed-mod folder order:

- Added the compatible FILE_FOCUS_ALL = -2 and FILE_FOCUS_RETAIL = -1 values and the FileSystem::setFocus() / getFocus() API.
- FileSystem now synchronizes focus with ArchiveFileSystem; the archive layer already had isolated per-managed-mod roots and focus-aware archive lookup.
- Read-only openFile, doesFileExist, and getFileInfo now resolve loose files from the focused mod folder first, then that mod's isolated archive root. Retail focus reads the retail loose/archive view. Focused reads do not silently fall through to a sibling mod or the merged view.
- Directory enumeration now follows the focused view for loose files as well as archives.
- The filename-only existence cache is bypassed outside FILE_FOCUS_ALL, because identical virtual paths can resolve to different files under different focuses.

Reference behavior: Reforged FileSystem.h (FILE_FOCUS values, setFocus, focusedLooseFile, modFolderFile) and FileSystem.cpp (setFocus, focused read paths); Reforged ArchiveFileSystem.h/.cpp (setFocus, focused archive root). Android adaptation maps focus indices to GXManagedMods::folders() from mods_active.txt, rather than Reforged's desktop -mod command-line list.

Files changed:
- Core/GameEngine/Include/Common/FileSystem.h
- Core/GameEngine/Source/Common/System/FileSystem.cpp

Commits:
- 2bdd540f4df6ba56220ee73a7df0c33441b4de99
- e47c0b4e3bf8d8348630dbad98a685fd2dca8b2d
- ffacdc5ff787da94df1111ca84ce251dc9b477c3
- be00f467596ece5de7e84a618fd08e8ccc69d9c0

Verification: source-level inspection only. No compile, Android build, filesystem test, or mixed-mod runtime test has been run. This API is not yet wired into the full mod-faction load lifecycle; the next step is to port the Reforged GlobalData focus loop and align PlayerTemplate's m_modIndex with Android's managed-mod order before adapting the complete SidesList script namespace.


### PlayerTemplate Reforged identity parity started (2026-12-27)

Added the Reforged-compatible zero-based mod identity to Android PlayerTemplate while retaining the existing Fusion source ID used by Android's source-qualified registries. New templates derive m_modIndex from the managed-mod folder prefix in the INI source identity (<folder>!<archive>), matching GXManagedMods::folders() order; base-game or non-managed sources remain -1. The header now exposes setModIndex/getModIndex/isRandomExcluded, and the constructor initializes the index to -1 as in Reforged.

Files changed:
- GeneralsMD/Code/GameEngine/Include/Common/PlayerTemplate.h
- GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp

Commits:
- 0e55d14fb2fffcf7d6ed8635418c9cae42ea58a3
- 5f1a61697a9146a9de44892b483fc79e39f7bacf

Verification: source-level inspection only. This does not yet change faction enumeration, random exclusion, source focus during INI loading, or Skirmish script ownership. Those remain pending; no native compile or Android build has been run.


### Reforged Skirmish AI / faction ownership audit (2026-12-27)

Compared the Android `SidesList` path with Reforged's `loadModSkirmishScripts`, `findSkirmishSideFor`, `findSkirmishSideNamed`, `ModScriptNames`, and `renameModMap` flow.

Findings:
- Android currently loads only the shared `Data\\Scripts\\SkirmishScripts.scb` in `prepareForMP_or_Skirmish` and matches script players to map sides by player-name string.
- Android's `ParsePlayersDataChunk` reads optional per-player dictionaries but discards them. Reforged retains those dictionaries to identify the faction each script player belongs to.
- Reforged keeps mod-owned AI sides and teams in separate records, qualifies player/default-team names, rewrites script references to objects/upgrades/sciences/powers/command buttons/audio, and selects a script side by both faction side and mod index. This is substantially more than loading one additional SCB file.
- Android does not contain Reforged's `ModNamespace` scanner/name-rewrite subsystem. Android already has source-qualified registries and source IDs, so the port must adapt Reforged's ownership model to source IDs rather than copy its `M<n>~` text rewriting blindly.
- `GXManagedMods::folders()` defines a stable zero-based order from `mods_active.txt`, highest priority first; `PlayerTemplate::m_modIndex` is derived from that same order.

No behavior change was made in this audit. The next implementation unit is to preserve source ownership for parsed SkirmishScripts players and teams, then add a source-qualified mod-AI side registry and route AI faction selection through it. Script parameter references must be audited before enabling those scripts, so same-named players/teams/assets cannot cross mod boundaries.

Verification: repository source inspection only. No compile, Android build, or runtime AI test.


### Managed-mod Skirmish AI ownership port (2026-12-27)

Implemented a first Android adaptation of Reforged's per-mod SkirmishScripts ownership flow.

Changed:
- `PlayerTemplateStore::findPlayerTemplateForMod(nameKey, modIndex)` resolves a faction definition from the managed-mod index. When a mod contains duplicate definitions across its BIG archives, the last loaded definition is selected to follow archive priority.
- `SidesList` now keeps managed-mod AI sides and their `ScriptTeams` in separate containers from map/retail skirmish data. The public skirmish-side/team accessors expose both collections to the existing `Player::initFromDict` source-aware matching path.
- `ParsePlayersDataChunk` now retains the per-player Dicts instead of discarding them, and a separate parser retains each mod's ScriptTeams until its owners are resolved.
- Each enabled managed mod is checked through its isolated `M<n>~Data\\Scripts\\SkirmishScripts.scb` path. This uses the Android FileSystem's managed-mod path resolver rather than switching the global focus during game loading.
- A mod AI side receives the exact faction `FusionSourceId`, `playerIsSkirmish`, and the matching mod's faction definition. Player and default-team names plus SIDE/TEAM script parameters receive the Reforged-style `M<n>~` namespace.
- Mod-owned ScriptTeams are kept separately and namespaced by their owner; map/retail teams remain in the existing team record.
- Temporary player dictionaries and ScriptTeams are cleared between files and after the retail script load.

Files:
- `GeneralsMD/Code/GameEngine/Include/Common/PlayerTemplate.h`
- `GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp`
- `GeneralsMD/Code/GameEngine/Include/GameLogic/SidesList.h`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Map/SidesList.cpp`

Commits:
- `0d7e3dc` — mod-index faction lookup declaration
- `87eb368` — mod-index faction lookup implementation
- `357411a` — separate mod-side and mod-team containers
- `69f3a2c` — SidesList loader declaration
- `3f81f4e` — managed-mod SkirmishScripts loader and ownership
- `6d667ea` — mark imported mod script players as skirmish AI
- `fccc90a` — reset per-file script metadata and explicit algorithm include

Important remaining parity work:
- Reforged's `ModScriptNames` also rewrites typed references to mod-owned objects, upgrades, sciences, special powers, command buttons, audio, and own-map assets. This Android increment currently rewrites SIDE and default TEAM references only. The typed references need a source-aware resolver or the corresponding namespace layer before claiming full script isolation for mods that reuse object names.
- The mod script's typed references and ScriptTeams unit-type fields have not yet been tested with colliding names across two mods.
- No C++ compile, Android APK build, emulator/device run, multiplayer determinism test, or skirmish AI runtime test has passed for this increment yet.

CI for current source commit `fccc90a` was queued/pending when checked:
- Build Android: run `52084812145`
- GeneralsX CI: run `52084812142`

This is a real source implementation increment, not a verified working multi-mod release.
