# Generals Mod Fusion — source-isolation audit

Date: 2026-12-26
Branch: `claude/generals-mod-fusion`
Audited revision: `e6c8b80176259b36025dd3bf4e4838b6c6a430e0` (continued Player initialization trace)

## Findings

### SpecialPower definitions

- `SpecialPowerStore::parseSpecialPowerDefinition` reads `INI::getSourceId()`.
- New definitions receive that source ID.
- Source-qualified lookup searches the requested source first and then the base-game namespace.
- The override-loading path explicitly clones the final override before applying source-owned changes.
- This is a useful pattern for source-local definitions, but runtime call sites still need an audit to ensure they pass the owning object's/player's source ID. The store's name-only API remains available and can still select a base definition.

### Upgrade definitions — unresolved isolation defect

- `UpgradeCenter::parseUpgradeDefinition` reads the INI source ID and calls `findNonConstUpgradeByKey(key, sourceId)`.
- That overload searches the requested source, but then falls back to `findNonConstUpgradeByKey(key)`, which returns a base-game template.
- Consequently, when a mod defines an upgrade whose name already exists in the base game, parsing can mutate the shared base-game template instead of creating a source-owned copy. With multiple selected mods, this can cause load-order-dependent cross-mod contamination.
- Simply deleting the fallback is not a complete fix: a mod-local copy may need to inherit the matching base upgrade's fields while receiving its own source identity and a deliberately chosen upgrade mask. The correct clone/mask semantics must be checked before changing this path.
- `Upgrade::xfer` currently serializes only upgrade status (version 1). Whether template identity must be added depends on how all live upgrade instances are reconstructed; do not change the save format until those call sites are traced.

### PlayerTemplate / faction definitions — major unresolved isolation gap

Additional caller trace:

- `Player::initFromDict` reads only `TheKey_playerFaction` (the faction name) from the player dictionary and calls `findPlayerTemplate(NAMEKEY(name))`.
- The same name-only lookup is repeated when matching a multiplayer/skirmish slot to a faction's side, including the civilian-script selection path. These lookups can choose the wrong faction when two loaded mods expose the same faction name.
- `Player::init(const PlayerTemplate*)` retains the selected template pointer and copies its side, base side, production modifiers, color, money, and handicap. This is a suitable point to retain the selected faction's source once the correct template has been resolved.
- `PlayerTemplateStore::getTemplateNumByName` also compares only the display/name string and returns the first match; this is another ambiguous API for duplicate names.
- The player dictionary currently carries no faction-source field. Therefore adding source-aware lookup to the store alone cannot fix runtime player creation: the source must be carried from the lobby/map/skirmish-side selection data into `Player::initFromDict`. Old maps without that field must continue to resolve through the base-game namespace.


- `PlayerTemplateStore::parsePlayerTemplateDefinition` reads the faction name and searches by `NameKey` only.
- `PlayerTemplateStore::findPlayerTemplate` also searches by `NameKey` only.
- `PlayerTemplate` currently has no Fusion source-ID member or source-aware lookup overload.
- Therefore two selected mods that define the same faction name cannot currently be represented as two independently addressable PlayerTemplates in this store. The legacy name-key aliases for old maps also need to remain intact when source-aware lookup is introduced.
- A safe implementation requires source identity to be added to PlayerTemplate, source-aware parse/find APIs, and migration of all runtime/UI/player creation call sites to use the appropriate source. Adding only a source field or parser overload would leave name-only callers ambiguous.

## Next implementation order

1. Trace lobby/map/skirmish dictionary creation and add a backward-compatible faction-source key; pass it into Player::initFromDict and its skirmish-side matching lookups.
2. Add source-aware PlayerTemplate storage and lookup while preserving legacy base-game lookup and old-map aliases.
3. Fix Upgrade parsing by cloning the appropriate base template into a source namespace without mutating the base template; verify mask semantics and all lookup consumers.
4. Audit SpecialPower runtime callers and save/load reconstruction before changing serialization.
5. Build and run mixed-mod tests with duplicate faction, upgrade, and special-power names.

## Verification limits

This is a source-level audit only. No native build, Android build, save/load round-trip, or in-game mixed-mod test was run for these findings.


### Lobby / Skirmish faction selection — source identity is lost at the player-dictionary boundary

Further trace of the selection path:

- The Skirmish options UI stores the selected faction as an integer in `GameSlot::m_playerTemplate`; `handlePlayerTemplateSelection` calls `GameSlot::setPlayerTemplate(index)`. The LAN preferences path also stores an integer selection. This means the UI's immediate selection is index-based, not name-based.
- `GameSlot` currently stores only `m_playerTemplate` and `m_origPlayerTemplate` integer indices. It has no explicit source ID. Those indices are only meaningful against the exact ordered PlayerTemplate list loaded on that peer.
- `GameSlot::getApparentPlayerTemplateDisplayName` resolves the integer through `PlayerTemplateStore`, confirming that the UI depends on this shared list.
- At game start, `PlayerList::newGame` reads each `SidesInfo` dictionary and passes it to `Player::initFromDict`. That dictionary currently contains a faction name, and `Player::initFromDict` resolves it by name only. The source-qualified identity from the lobby selection is therefore not represented in the runtime player dictionary.
- Map-authored Sides chunks serialize complete Dict objects, so a new optional source field can be backward-compatible for new Fusion-generated maps/sides while old maps naturally omit it. However, the network GameSlot protocol and the path that converts lobby slots into side dictionaries still need coordinated changes; changing only the GUI index or PlayerTemplateStore is insufficient.
- Skirmish AI templates are separately held in `TheSidesList->getSkirmishSideInfo()`; all three matching paths in `Player::initFromDict` currently resolve those faction names without source identity. The selected source must be preserved through AI/civilian side matching as well as the human slot.

Implementation consequence:

1. Keep the current integer index as the local UI selection, but bind it to a stable `FactionSourceId` + faction key in the selected PlayerTemplate. Do not treat the vector index as a cross-peer or persisted identity.
2. Add source identity to the player/AI side Dicts at the point where lobby slots and skirmish definitions become runtime sides. Use an optional key so legacy maps remain base-game/name-only.
3. Add source-aware PlayerTemplate lookup and use it in the initial player resolution and every skirmish/civilian matching branch.
4. Ensure lobby/network serialization carries the stable source identity, or deterministically reconstructs it from a synchronized Fusion load plan. A raw per-process source index is not safe for multiplayer/lockstep.
5. Preserve old faction aliases only for legacy dictionaries that do not provide a source ID; a source-qualified lookup must not silently collapse a mod faction onto a base-game alias.

No runtime code was changed in this audit step because the exact slot-to-side conversion and network serialization boundary must be modified together to avoid a UI-only implementation that still launches the wrong faction.


## Implementation checkpoint — PlayerTemplate source namespace

Committed on the Fusion branch after the audit:

- `PlayerTemplate` now carries a `m_fusionSourceId` identity with accessors.
- `PlayerTemplateStore` now has source-qualified lookup and source-qualified name-to-index lookup. Source-qualified lookup checks the exact source first and optionally falls back only to a base-game template; it never falls through to another Fusion mod. Legacy alias normalization remains confined to the old name-only/base-game path.
- `parsePlayerTemplateDefinition` now reuses definitions only inside the current INI source namespace. A same-named faction from a different selected mod is stored as a separate template instead of mutating the first one.
- Added optional `playerFactionSource` to player dictionaries.
- `SidesList::addPlayerByTemplate` accepts an optional stable source ID and writes it into the generated side dictionary when supplied. Existing callers remain source-compatible through the default empty argument.
- `Player::initFromDict` now resolves the selected faction using the dictionary source ID. All three skirmish-side matching paths (skirmish detection, civilian script lookup, and AI script lookup) now use each side's own source ID.

### Remaining work in this path

- The current Skirmish/LAN `GameSlot` still stores only a numeric PlayerTemplate index. The stable source ID must be added to the slot selection state and carried through network serialization/lockstep setup; a local index must not be treated as a synchronized identity.
- The UI that builds the available faction list and the code that turns GameSlots into runtime Sides dictionaries still need to pass the selected template's source ID. The new SidesList overload is the injection point, but it is not yet wired to every lobby/start-game path.
- Map-authored old dictionaries without `playerFactionSource` continue through legacy lookup. Source-qualified dictionaries resolve exact source first and base-game fallback second.
- Source identity for multiplayer must be stable across peers (the selected Fusion source ID from the deterministic mod load plan), not a process-local ordinal.

This checkpoint is source code only. Native/Android compilation and mixed-mod runtime tests remain outstanding.


### Mobile engine faction enumeration and slot-to-player propagation

Follow-up implementation on `GeneralsMD` and shared `Core`:

- Ported the stable combined PlayerTemplate enumeration model into the mobile engine: legacy/base-game factions remain in the legacy list, Fusion-owned factions are enumerated separately, and the Skirmish selector uses a deterministic combined order (base factions first, Fusion factions after).
- Legacy `findPlayerTemplate(name)` and legacy name-to-index lookup now stay in the base-game namespace. Source-qualified parsing creates/reuses only the matching source-owned PlayerTemplate, preventing same-named definitions in different mods from mutating one another.
- Skirmish preferences now persist the faction name plus source ID as well as the old numeric index. On load, the name/source pair is preferred and the numeric index remains a backward-compatible fallback.
- `GameSlot::setPlayerTemplate` captures the selected template's Fusion source from the combined selector. The Skirmish snapshot format was advanced (Generals v3 / Online v5) to serialize both current and original faction source IDs. Loading older snapshot versions explicitly clears absent source fields before restoring the selected template.
- Traced the actual lobby-slot-to-runtime-side conversion to `GameLogic::startNewGame`. It now resolves the selected faction through `getNthSelectablePlayerTemplate` (the same index space used by the selector) and writes the source identity into the player Dict under the shared optional `playerFusionSource` key.
- `Player::initFromDict` now reads that source identity for initial faction resolution and uses source-qualified lookups for the Skirmish/civilian/AI matching paths. Those matches also compare the resolved template owner, not just the human-readable Side string.
- `SidesList::addPlayerByTemplate` can accept a source ID and writes the same optional `playerFusionSource` key. Existing one-argument calls remain valid through the default argument. Old map dictionaries without the key continue through legacy base-game lookup.

Files changed:
- `GeneralsMD/Code/GameEngine/Include/Common/PlayerTemplate.h`
- `GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp`
- `GeneralsMD/Code/GameEngine/Source/Common/RTS/Player.cpp`
- `GeneralsMD/Code/GameEngine/Include/Common/WellKnownKeys.h`
- `GeneralsMD/Code/GameEngine/Include/GameLogic/SidesList.h`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Map/SidesList.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/System/GameLogic.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameClient/GUI/GUICallbacks/Menus/SkirmishGameOptionsMenu.cpp`
- `Core/GameEngine/Include/GameNetwork/GameInfo.h`
- `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`

Remaining checks:
- Audit the implementation of `PopulatePlayerTemplateComboBox` and all LAN/online slot option serialization to ensure every selector path uses the combined list and peers agree on the same Fusion load plan. The local Skirmish snapshot now preserves source strings, but the LAN/GameSpy textual slot protocol still transmits the numeric selector index; it relies on identical deterministic mod selection/order on every peer.
- Confirm map-authored Skirmish side dictionaries receive `playerFusionSource` when they refer to a mod-owned faction. A source-less legacy map side remains a base-game side; source matching intentionally prevents it from being mistaken for a same-Side faction from another mod.
- Continue the Upgrade mask/clone audit and SpecialPower runtime caller audit.

Verification: source inspection only. No native build, Android build, multiplayer lockstep test, map compatibility test, or mixed-mod runtime test has been run.


### Skirmish selector wiring and snapshot compatibility follow-up

- The shared `PopulatePlayerTemplateComboBox` helper was the remaining reason Fusion factions were not visible in the actual Skirmish menu. It previously enumerated only legacy templates. It now accepts an explicit `allowFusionFactions` option, uses the combined selector when enabled, keeps same-Side factions from different source IDs distinct, and labels Fusion entries with their source name. Only the Skirmish menu opts in; existing LAN/WOL callers retain legacy behavior through the default `FALSE`.
- The Skirmish menu now opts into Fusion factions. Its saved preference resolution uses the stable faction name/source pair first and falls back to the old numeric preference for older configuration files.
- A final review found the last AI script-side matcher still compared only the Side string. It now also compares the resolved faction source, matching the source checks in the other two Skirmish/civilian paths.
- Snapshot version compatibility was corrected after tracing the existing Online-only superweapon/start-cash fields. Generals snapshot version 3 is source identity only; it must not enter the Online field block. That block now starts at Generals version 4 / Online version 3, preserving both prior layouts.

Additional files changed:
- `GeneralsMD/Code/GameEngine/Include/GameNetwork/GUIUtil.h`
- `GeneralsMD/Code/GameEngine/Source/GameNetwork/GUIUtil.cpp`

The LAN/GameSpy textual slot protocol now supplements the legacy numeric index with a stable `(sourceId, factionName)` identity in the optional `FS=` extension. New peers resolve that pair locally; the earlier two-field form is accepted only when its numeric index already belongs to the declared source. Packet-size limits and cross-version behavior still require runtime validation. Mod-owned map Skirmish-side dictionaries still need end-to-end verification that their optional `playerFusionSource` is populated before AI side matching.


## Follow-up audit — lobby protocol and source-dependent runtime references

The original lobby-to-player source-loss gap has been addressed in the current branch. `GameSlot` stores current and original source IDs; Skirmish snapshot versions serialize them; the LAN/GameSpy textual GameInfo protocol adds an optional percent-encoded `FS=` extension after the legacy `S=` slot list. The current extension carries slot index, source ID and stable faction INI name; receivers resolve by source plus faction name instead of trusting a peer-local numeric index. The older two-field extension remains guarded by a source/index ownership check. Parsing legacy messages without an FS entry preserves base-game behavior. `GameLogic::startNewGame` writes the stable source to the player Dict under the declared `playerFusionSource` key. The same key is used by `Player::initFromDict` and `SidesList::addPlayerByTemplate`.

Skirmish script matching now prefers the selected source's own side template and permits a source-less base-map side as a generic fallback for a mod-owned faction. A side explicitly tagged to a different mod is not accepted as a fallback.

Upgrade audit findings: source-owned UpgradeTemplate copies receive unique mask bits; the default/template clone path is source-aware; Player snapshot v9 serializes upgrade source IDs; INI upgrade references and GrantUpgradeCreate are source-aware; Object grant-upgrade and UpgradeDie runtime paths now resolve through the owning ThingTemplate/producer source. SpecialPower INI references were already source-aware, but ordinary non-override Fusion SpecialPower creation failed to tag the new template and used only the base DefaultSpecialPower. This is corrected: the default lookup is source-aware and the created template receives its source ID.

Recent implementation commits include `a2a5f30ca90b547f29f07e6abff31d2bac9564f8`, `d8777ef3a10e5776e8f5060fac20c73585f69b53`, `f83cc0c6013124936815ac2ecb3a3fef6b567425`, `eb614174bcc3b4cd7871e4e841323c7cd28ffbf8`, and `85361bd1ca6b5405f961d46430d4fdb1bf073f7d`.

Remaining: inspect all multiplayer packet paths and packet-size bounds; validate source IDs and mod-load-plan agreement across peers; verify source tags on mod-owned map/Skirmish script dictionaries; inspect every remaining upgrade grant path and SpecialPower creation path. Native/Android builds, lockstep tests, duplicate-name cross-mod tests, and mixed-mod gameplay remain unverified.


### Science and command UI source-isolation follow-up (2026-12-26)

Source inspection confirms several adjacent systems already preserve the selected mod namespace:

- `INI::parseScienceVector` passes the active INI source ID to `INI::scanScience`. `ScienceStore::friend_parseScienceDefinition` creates a source-qualified ScienceType and records the source ID on ScienceInfo; `friend_lookupScience` prefers the exact source and only then falls back to the base-game science. Prerequisite vectors therefore retain source-qualified ScienceType values rather than resolving later by display name.
- `CommandSet` stores a Fusion source ID. CommandSet parsing resolves each referenced CommandButton using the owning set's source ID. Source-aware CommandButton and CommandSet lookup prefer the exact source and allow only a base-game fallback; they do not select a sibling mod's same-named entry.
- Player purchase-science command-set lookup passes the selected PlayerTemplate's Fusion source ID for all three purchase ranks. This connects the faction source identity to its source-owned purchase UI.

New unresolved risk found in PlayerTemplate production modifiers:

- `ProductionCostChange`, `ProductionTimeChange`, and `ProductionVeterancyLevel` parse the referenced build template using plain `NAMEKEY(name)` and store the result in maps keyed only by NameKeyType. The parser does not incorporate `INI::getSourceId()` for these references. Before changing this, trace the consumers and determine whether Fusion object-template names are already canonicalized/namespaced at the point where those maps are queried. If consumers also use raw NameKey values, same-named build templates across mods can still collide in faction production modifiers. Do not patch only the parser: the producer/consumer key contract must be changed together.

Next implementation tasks:
1. Trace all consumers of the three PlayerTemplate production-modifier maps and establish whether object NameKeys are source-qualified at lookup time.
2. If they are not, introduce a source-aware key consistently at parse and lookup, preserving base-game behavior and legacy map compatibility.
3. Continue the remaining runtime audit for upgrade grants, SpecialPower creation, LAN/GameSpy packet framing, and source agreement across peers.

Verification: source inspection only. No native/Android build or mixed-mod runtime test has been run.


### Production modifier consumer trace — confirmed source-key mismatch

The follow-up trace is now complete for the three PlayerTemplate production-modifier maps:

- `PlayerTemplate::parseProductionCostChange`, `parseProductionTimeChange`, and `parseProductionVeterancyLevel` store entries under `NAMEKEY(buildTemplateName)` only; the active INI source ID is not included.
- `Player::init(const PlayerTemplate*)` copies those three maps unchanged into the runtime Player.
- `Player::getProductionCostChangePercent`, `getProductionTimeChangePercent`, and `getProductionVeterancyLevel` query those maps using `NAMEKEY(buildTemplateName)` only. The runtime lookup contract is therefore also source-blind; this is not merely a parser-side concern.
- The current `Player` lookup APIs accept only a display/template name, so changing the parser to source-qualified keys alone would make the modifiers stop matching. The next code change must carry the produced ThingTemplate's source identity into the Player lookup calls, or introduce a stable composite key shared by both sides of the contract.
- Preserve the existing one-argument APIs for legacy/base-game callers and old maps. For Fusion objects, resolve exact source first and allow base-game fallback only; never allow a same-named sibling mod to satisfy the lookup.

This confirms a real remaining cross-mod collision risk when different mods define same-named build templates and production modifiers. No code change was made yet: the call sites that supply build-template names must be migrated together with the Player API and parser. The earlier recommendation to avoid a parser-only patch remains in force.


### Production modifier source-key isolation implemented (GeneralsMD)

Implemented on the Fusion branch:

- `PlayerTemplate` production modifier parsing now builds a key from the stable Fusion source ID plus the ThingTemplate name. Untagged/base-game INI entries retain their original `NAMEKEY(templateName)` key.
- `Player` now exposes source-aware overloads for cost, time, and starting-veterancy modifier lookup. They check the exact source-qualified key first and then the base-game key; they never search a sibling mod's namespace. The original one-argument methods remain and preserve legacy/base-game behavior.
- `Object::Object` passes the produced ThingTemplate's Fusion source ID when applying its initial production veterancy.
- The map typedefs remain keyed by `NameKeyType`, so no snapshot/map serialization layout change was required.

Changed files:
- `GeneralsMD/Code/GameEngine/Source/Common/RTS/PlayerTemplate.cpp`
- `GeneralsMD/Code/GameEngine/Include/Common/Player.h`
- `GeneralsMD/Code/GameEngine/Source/Common/RTS/Player.cpp`
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Object.cpp`

Verification: reviewed the four Git diffs and traced the runtime starting-veterancy call into the source-aware overload. No compiler, native/Android build, or mixed-mod gameplay test has been run. Cost/time source-aware overloads are available for their production callers; a repository-wide compile/runtime audit is still needed to confirm every consumer passes the ThingTemplate source where applicable.


### Production modifier call-site trace — exact runtime owners identified

The three consumers have now been traced to their actual engine call sites:

- `ThingTemplate::getBuildCost` calls `Player::getProductionCostChangePercent(getName())`.
- `ThingTemplate::getBuildTime` calls `Player::getProductionTimeChangePercent(getName())`.
- `Object` creation initializes starting veterancy through `controller->getProductionVeterancyLevel(getTemplate()->getName())`.

The faction owner is already available at all three call sites as the `Player` argument/controller. `Player::getFusionSourceId()` returns the selected PlayerTemplate's stable source ID. This is the correct namespace for faction production modifiers: the modifier is declared by the faction's own PlayerTemplate, and its referenced build-template name may refer either to a template in that same mod or to a base-game template.

Implementation contract for the next patch:

1. Preserve the existing unqualified maps and methods for legacy/base-game definitions and callers.
2. Add source-indexed production cost, production time, and production veterancy maps to PlayerTemplate and Player, keyed by source ID and then existing NameKeyType. Parse non-empty INI source IDs into those maps; leave empty-source definitions in the existing legacy maps.
3. Copy the source-indexed maps from PlayerTemplate to Player during initialization.
4. Add source-aware Player lookup overloads. They must check the exact faction source map first, then fall back to the legacy/base map; they must never inspect another mod's map.
5. Update the three traced consumers to pass `Player::getFusionSourceId()` (or the equivalent controller source) with the build-template name.
6. Mirror the shared-engine behavior in both Generals and GeneralsMD trees where those files are duplicated. Keep the shared typedef change in Core.

This resolves the API design without depending on ThingTemplate having a source field: the modifier namespace belongs to the producing faction, not to the produced template. No parser-only or name-only partial patch has been applied.


### Production modifier source isolation — implemented in Generals and GeneralsMD

The production modifier collision identified above has now been fixed in both engine trees.

Implementation:

- Added source-indexed map types in shared `Core/GameEngine/Include/Common/STLTypedefs.h`: source ID NameKey -> existing build-template NameKey -> modifier value. The original unqualified map types remain unchanged for base-game/legacy definitions.
- `PlayerTemplate` now keeps separate source-owned cost, time, and starting-veterancy maps, exposes const accessors, and copies no source data into the legacy maps.
- The three PlayerTemplate INI parsers now read `ini->getSourceId()`. A non-empty source writes only into that source's nested map; an empty source writes to the original legacy map.
- `Player` copies all three source maps from its selected PlayerTemplate during initialization.
- Added source-aware overloads for cost, time, and starting-veterancy lookup. They query the exact selected faction source first and fall back only to the legacy/base map. They never scan sibling mod sources. The original one-argument APIs remain available and unchanged in behavior.
- `ThingTemplate::calcCostToBuild` and `ThingTemplate::calcTimeToBuild` now pass the producing player's Fusion source ID to the source-aware lookup.
- `Object` initialization now passes the controlling player's faction source ID when resolving starting veterancy. This deliberately uses the faction's source, not the produced ThingTemplate's source: the bonus belongs to the faction definition.
- Mirrored the implementation in both `Generals/Code/GameEngine` and `GeneralsMD/Code/GameEngine`. Removed the older GeneralsMD composite-name helper so both trees use the same explicit nested source-map contract.

Compatibility:

- Legacy INI entries with an empty source remain in the original maps.
- Existing one-argument Player lookup APIs continue to read those legacy maps.
- Source-aware lookups fall back to base-game entries only when the exact faction source has no matching modifier.

Review notes:

- The source ID key is converted through the same `NAMEKEY` name-key generator used by the engine. Build-template keys remain ordinary `NAMEKEY(templateName)` values inside each isolated source bucket.
- No snapshot format change is needed: these maps are faction template configuration copied into the runtime Player, not mutable per-player save-state.

Verification status: all touched files were re-fetched from the branch and checked for expected declarations, parser writes, Player copies, lookup overloads, and call-site propagation. The repository has not yet been compiled in this environment; Android/native build and mixed-mod runtime tests remain outstanding.


### LAN/GameSpy options buffer — FS extension capacity reservation

The optional `FS=` field was previously appended after the legacy slot list, but human-name truncation calculated its available capacity without accounting for the new suffix. This could make a valid long source ID push the serialized options string beyond `m_lanMaxOptionsLength` even though the old slot-name budget had been respected.

Correction in `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`:

- The source list is now encoded once before the slot list is emitted.
- The exact serialized `FS=...;` suffix length is reserved in the per-human-slot name budget.
- The same precomputed suffix is appended after the unchanged legacy `S=` slot list.
- This avoids duplicate source encoding and ensures name truncation accounts for the extension's real byte length.

The existing final `m_lanMaxOptionsLength` debug assertion remains as a guard for any other fixed-field overflow. The change does not alter the legacy slot-list syntax or the source-ID parser. Multiplayer packet compatibility and mixed-version behavior still require runtime testing.


### Production modifier lifecycle cleanup — neutral Player initialization

Follow-up review of the completed source-aware production modifier implementation found one lifecycle gap in both engine trees: the neutral-player (`Player::init(nullptr)`) branch cleared the three legacy production modifier maps but did not clear the three new source-indexed maps. Although normal player construction initializes these maps once, leaving stale source buckets during reinitialization could allow a neutral/reused Player instance to retain faction-owned production modifiers.

Correction:
- The Generals and GeneralsMD neutral-player initialization branches now clear `m_sourceProductionCostChanges`, `m_sourceProductionTimeChanges`, and `m_sourceProductionVeterancyLevels` alongside the legacy maps.
- The selected PlayerTemplate (`pt != nullptr`) path already replaces all six maps by assignment from the selected template, so no additional reset is needed there.

Commits:
- `21bdcfa6e6aee3117984fe01f9b05ed06aa207f7` — Generals Player reset.
- `2a30a09be2663e0b95aa23353ba4a6f79743d9a3` — GeneralsMD Player reset.

Verification: source-level diff and call-site inspection only. No compiler, native/Android build, or in-game mixed-mod test has been run.


### Upgrade runtime lookup parity — Generals source isolation completed

A cross-tree audit found that GeneralsMD already used source-aware runtime lookup in `GrantUpgradeCreate` and `UpgradeDie`, while the corresponding Generals files still used name-only lookup. The Generals upgrade parser also retained an unsafe fallback: when a mod-owned upgrade was not yet present, `findNonConstUpgradeByKey(key, sourceId)` could return the base-game template, allowing a mod INI definition to mutate shared base data.

Corrections committed to the Generals tree:
- `UpgradeCenter::findNonConstUpgradeByKey(key, sourceId)` now returns only an exact source-owned definition for non-empty source IDs; if absent, it returns null so the parser creates a new source-owned template. Empty source IDs continue to use the legacy base-game lookup.
- Both `GrantUpgradeCreate` resolution paths now pass the owning object's ThingTemplate Fusion source ID.
- `UpgradeDie` now resolves the upgrade using the producer object's ThingTemplate Fusion source ID, matching the source that granted the producer's upgrade.

Commits:
- `ede2377634d6c2f9f4ba32b42d3751e710d05bc8` — prevent source-owned upgrade parsing from mutating base/sibling templates.
- `ec4b16c5ee279b00832605ac05ebab847e7cb20b` — source-aware GrantUpgradeCreate runtime lookup.
- `94bbf663910d4fed70e42b39ee9daa3bc170baf4` — source-aware UpgradeDie runtime lookup.

GeneralsMD already contained the corresponding source-aware runtime calls and safe parser behavior; this patch brings Generals into parity. Verification: inspected both engine trees and confirmed the changed runtime call sites use the owning producer/object source. Build and mixed-mod gameplay tests remain outstanding.


### SpecialPower definition isolation — override-chain leak closed

A parity review of `SpecialPowerStore::parseSpecialPowerDefinition` found that both engine trees fell back to the base-game SpecialPower when a Fusion source had no same-name source-owned definition, even in `INI_LOAD_CREATE_OVERRIDES`. The parser then appended the mod's override to the base template's override chain. That made a mod-owned INI override capable of changing the final override seen by base-game and other mod references.

Corrections:
- Generals and GeneralsMD now use the legacy base-template override-chain fallback only when `sourceId` is empty.
- When a Fusion source has no local template to override, the existing creation path builds a separate source-owned template from that source's `DefaultSpecialPower` (which can fall back to the base default as a copy), sets the source ID, and stores the template independently. It no longer links the mod override into the base template's chain.
- Generals' ordinary (non-override) SpecialPower creation now mirrors GeneralsMD: it initializes from `DefaultSpecialPower` with source-aware lookup and records `sourceId` on the created template. Previously those templates were accidentally left source-less.
- `INI::parseSpecialPowerTemplate` in Core already resolves non-empty source IDs through `findSpecialPowerTemplate(name, sourceId)`, which selects the exact source first and only then the base template; it does not select a sibling mod's template. No parser change was needed there.

Commits:
- `79224d516d4f08d16221437a2eabfe8bc35f1b57` — Generals SpecialPower override and ordinary definition isolation.
- `13eef9aa8f5b1c0c5863a8e664c95b1dbdc7b930` — GeneralsMD SpecialPower override isolation.

Verification: source-level comparison of both parser implementations and Core's SpecialPower reference parser. Native/Android build and mixed-mod runtime tests remain outstanding.


### Weapon save/load source identity parity — strict source restoration

A parity check of `Weapon::xfer` found that Generals restored version-4 Fusion weapons using the exact `(template name, source ID)` lookup, while GeneralsMD passed `allowBaseFallback = TRUE`. A serialized source-owned weapon must be restored from that exact source: silently substituting a same-named base weapon when the source definition is missing can change weapon behavior and conceal an incomplete mod load. Older save versions (before source IDs were serialized) still use the legacy base lookup.

Correction:
- GeneralsMD now uses the same strict two-argument source-aware lookup as Generals for version-4 snapshots.
- Base fallback remains available to INI dependency references that intentionally share base-game weapon definitions; it is no longer used to restore a serialized object whose owning source was explicitly recorded.

Commit:
- `3abb18dc2c29c48a40a6dde8e2954e413c3e5fc1` — require exact source when restoring serialized Fusion weapons.

Verification: compared both engine `Weapon::xfer` implementations and confirmed matching version-4 source-aware lookup behavior. No build or save/load runtime test has been run.


### FXList and ParticleSystem nested-reference audit

Reviewed the shared Core implementation used by both Generals and GeneralsMD:

- `FXListStore::parseFXListDefinition` stores Fusion definitions under a source-qualified key and tags each `FXList` with its owning source before parsing its nuggets.
- `FXList::addFXNugget` propagates that owner source to every nugget, including nested `FXListAtBonePos` and particle-system nuggets.
- `INI::parseFXList` resolves nested FXList references using the active INI source ID. `findFXList(name, sourceId)` checks that exact source first and only then the untagged base-game store; it never searches sibling mod namespaces.
- Particle-system nuggets resolve `Name` with the owning FXList source. `ParticleSystemManager::findTemplate(name, sourceId, allowBaseFallback)` performs exact source lookup and optional base-only fallback.
- ParticleSystem definitions are stored in separate source-qualified maps. Slave systems use strict same-source lookup (`allowBaseFallback = FALSE`); per-particle attached systems allow intentional base-game fallback but not sibling-mod fallback. Particle-system save/load also records the source ID and restores with strict source lookup.
- `INIParticleSys.cpp` is identical in behavior across Generals and GeneralsMD: it finds/overrides only within the active source and creates a separate template when a same-named definition exists only in another mod.

No code change was required in this pass: the traced nested FXList/ParticleSystem path already preserves source ownership end-to-end. Remaining risk is broader call-site coverage outside these traced paths and runtime validation with two mods that deliberately reuse FXList/ParticleSystem names.

Verification: source-level inspection of `Core/GameEngine/Source/GameClient/FXList.cpp`, `Core/GameEngine/Source/Common/INI/INI.cpp`, `Core/GameEngine/Source/GameClient/System/ParticleSys.cpp`, and both Generals/GeneralsMD `INIParticleSys.cpp` files. No native or Android build/gameplay test has been completed.


### Audio event metadata isolation — verified, asset-path ownership remains open

Reviewed the shared Core audio implementation:

- `AudioManager::newAudioEventInfo(name, sourceId)` stores each Fusion audio definition in a source-qualified map. `findAudioEventInfo(name, sourceId, allowBaseFallback)` checks the exact source first and then, only when allowed, the base-game map.
- `AudioManager::getInfoForAudioEvent` resolves with the event's `FusionSourceId`; `AudioEventRTS` caches the resolved definition owner separately from the event's requesting source and invalidates the cache when the owner no longer matches.
- INI parsing for music, sound effects, and dialogs creates source-owned definitions and copies only the base default templates as defaults. Mod music tracks are not inserted into the base playlist.
- `FXList` Sound nuggets explicitly propagate their owning source to `AudioEventRTS`.

Open limitation found (not patched): `AudioEventRTS::adjustForLocalization` deliberately skips the global localized-file probe for Fusion-owned audio because that probe can select a sibling mod's file. However, the normal audio filename is still opened through the merged virtual filesystem using a relative path. If two selected mods ship different audio assets under the same relative path, metadata can be source-correct while the VFS may still return the wrong mod's asset depending on archive precedence. Fixing this safely requires a source-aware archive/file lookup contract, not another name-map change. This is recorded as a remaining isolation task; no speculative filesystem change was made.

Verification: source-level inspection of `AudioEventRTS.h/.cpp`, `GameAudio.cpp`, `INIAudioEventInfo.cpp`, and FXList sound nugget source propagation. Audio playback with colliding filenames has not been runtime-tested.


### DamageFX nested FX references — source ownership verified

Reviewed Generals and GeneralsMD `DamageFXStore` and the `DamageFX` field parsers:

- DamageFX definitions are stored in separate base and source-qualified maps; a same-named DamageFX in another selected mod is not reused.
- `INI::parseDamageFX` resolves a referenced DamageFX using the active INI source and allows only the documented base fallback.
- `DamageFX::parseMajorFXList` and `parseMinorFXList` delegate to `INI::parseFXList` while the source INI is active. The stored FXList pointers therefore resolve to the owning mod's FXList first (or an intentional base-game effect), and the runtime `doDamageFX` executes those already-resolved pointers rather than performing a name-only lookup.
- The two engine trees use the same source-aware store and parser behavior; no parity patch was needed.

Verification: source-level inspection of both `DamageFX.cpp` and `INIDamageFX.cpp`, plus the shared Core `INI::parseFXList` path. No code change required; runtime collision testing remains outstanding.


### Audio asset lookup follow-up — duration path fixed

A deeper trace of the Android OpenAL backend refined the earlier open issue:

- Ordinary Fusion sound playback was already source-aware: `OpenALAudioFileCache::getBufferForFile(OpenFileInfo(event))` derives the owning mod folder from `AudioEventRTS::getAudioDefinitionSourceId()`, resolves the exact per-mod `FileInstance`, opens that archive slot, and includes the source ID in the audio cache key.
- Streaming music/dialog playback in `OpenALAudioManager::play` likewise resolves the source folder and opens the corresponding archive instance. Therefore the earlier note that normal playback could choose a sibling mod's same-path file does not apply to these Android OpenAL playback paths.
- A real remaining gap existed in `AudioManager::getAudioLengthMS`: it converted the event's attack/main/decay filenames to plain strings and called `getFileLengthMS(AsciiString)`. That discarded the event source, so duration probes could use the merged global file/cache namespace even though actual playback was source-aware.
- Fixed by adding an event-aware `getFileLengthMS(const AudioEventRTS*)` virtual overload. The generic base implementation retains legacy behavior; Android OpenAL overrides it and measures attack, sound, and decay through event-backed `OpenFileInfo` objects, preserving the resolved definition source and source-qualified cache key.

Files changed: `Core/GameEngine/Include/Common/GameAudio.h`, `Core/GameEngine/Source/Common/Audio/GameAudio.cpp`, `Core/GameEngineDevice/Include/OpenALAudioDevice/OpenALAudioManager.h`, `Core/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioManager.cpp`.

Verification: re-fetched all four changed files and confirmed the new overload, call path, and OpenAL event-backed cache use. Native/Android compilation and runtime tests (including two mods with same relative audio path and duration queries) are still required; no build success is claimed.


### Locomotor definitions — cross-source override leak fixed in both engines

The next dependency audit found a real isolation bug in `LocomotorStore::parseLocomotorTemplateDefinition`:

- Runtime lookup for a unit's locomotor was already correct: `AIUpdateModuleData::parseLocomotorSet` asks for the unit INI's source and `findLocomotorTemplate(name, sourceId)` checks that source before allowing the base-game template as a fallback.
- Definition parsing was not correct. The same lookup function also fell back to the base template while parsing a mod-owned `LocomotorTemplate`. If the mod used a name that existed in the base game, `newOverride()` attached the mod's definition to the base template's global override chain. That could alter base units and other selected mods.
- Fixed in both Generals and GeneralsMD: parsing a source-owned definition now searches only that source's existing locomotor roots. If none exists, it creates an independent source-owned template. When a same-named base locomotor exists, the new source-owned template is seeded from the final base values, then its copied `Overridable` chain state is detached before applying the mod's fields. Same-source later overrides remain attached only to their own source root.
- Added `Overridable::resetOverrideState()` in both engine trees to safely detach a copied template from its original override chain without changing or deleting the original chain.
- Base-game (empty source ID) parsing retains the legacy override behavior. Runtime lookup still intentionally permits base-game locomotors as fallbacks, but never returns a sibling mod's locomotor.

Files changed: `Generals/Code/GameEngine/Include/Common/Overridable.h`, `GeneralsMD/Code/GameEngine/Include/Common/Overridable.h`, and both `GameLogic/Object/Locomotor.cpp` files.

Verification: source-level review of the parser, source-qualified runtime lookup, `AIUpdateModuleData::parseLocomotorSet`, and LocomotorSet snapshot serialization in both engines. No build or in-game mixed-mod test has yet confirmed this change.


### Armor and weapon projectile dependency cross-check

After the Locomotor fix, checked the dependent unit/weapon paths in both Generals and GeneralsMD:

- `ThingTemplate::parseArmorTemplateSet` parses `Armor` and `DamageFX` fields while the owning ThingTemplate INI source is active. `INI::parseArmorTemplate` resolves a same-source armor first and then permits only the base-game fallback; `ArmorStore::parseArmorDefinition` creates a distinct source-keyed armor definition rather than modifying the base map.
- `AIUpdateModuleData::parseLocomotorSet` resolves each referenced locomotor with the owning INI source. After the parser fix above, a mod's explicit same-named definition is now source-local, while a mod that does not define one can still use the base locomotor.
- `WeaponTemplate::resolveNames` resolves projectile ThingTemplates, fire/detonation OCLs, projectile exhaust ParticleSystems, projectile FXLists, and laser objects with the weapon's Fusion source ID and the documented base fallback. Weapon snapshots retain the source ID for restoration.
- The corresponding source-aware paths are present in both engine trees. No further code changes were needed in Armor/Weapon dependency resolution in this pass.


### Per-unit FXList lookup — source identity fix in both engines

A focused follow-up over `ThingTemplate` found one remaining source-less dependency lookup:

- `ThingTemplate::parsePerUnitFX` parses unit-specific FX entries (for example, named effects attached to a particular unit) while the owning unit INI's Fusion source ID is available.
- Its helper `parseArbitraryFXIntoMap` previously called `TheFXListStore->findFXList(token)` without that source ID. When two selected mods defined the same FXList name, the unit could bind to the base/global FXList instead of its own mod's definition.
- Updated both Generals and GeneralsMD to call `findFXList(token, ini->getSourceId())` for source-owned unit definitions. The existing FXListStore overload resolves the exact source first and only then falls back to the base-game definition; source-less base INIs retain the legacy lookup.
- The parallel `DamageFX` parser was checked: it already delegates `MajorFX`/`MinorFX` references to `INI::parseFXList`, which is source-aware. ParticleSystem, DamageFX, OCL, Weapon, Science, Upgrade, and SpecialPower field parsers in Core were also checked for source propagation in this pass.

Files changed: `Generals/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp` and `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp`.

Verification: confirmed both call sites now pass `ini->getSourceId()` and that the Core `FXListStore` exposes the source-aware overload. Runtime validation with colliding FXList names and a full Android/native build remain outstanding.


### Per-unit audio event source propagation — fixed in both engines

A related issue was found beside the per-unit FXList parser:

- `ThingTemplate::parsePerUnitSounds` creates `AudioEventRTS` instances for unit-specific sounds such as turret movement/loop events.
- The parser set only the event name and left the Fusion source ID empty. This bypassed the source-aware audio file/cache routing added earlier for regular `AudioEventRTS` definitions; identical event names in multiple mods could therefore resolve against the wrong/global audio definition.
- Both Generals and GeneralsMD now call `a.setFusionSourceId(ini->getSourceId())` when constructing each per-unit audio event. This matches the Core INI sound parser, which already assigns the active source ID to parsed audio events.

Files changed: `Generals/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp` and `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp`.

Verification: confirmed `AudioEventRTS::setFusionSourceId` exists and the standard INI sound parser already propagates the source. Runtime testing with identical per-unit sound event names in two mods is still outstanding.


### Unit science prerequisites — source-qualified lookup fixed in both engines

A final pass through `ThingTemplate` prerequisites found that object prerequisites were source-aware during `ProductionPrerequisite::resolveNames`, but science prerequisites were resolved too early without source identity:

- `parsePrerequisiteScience` previously called `INI::scanScience(token)` and therefore could bind a same-named science to the base/global science registry rather than the owning mod's science definition.
- Updated both Generals and GeneralsMD to call `INI::scanScience(token, ini->getSourceId())`. The overload is declared in Core `INI.h` and routes through the source-aware ScienceStore lookup.
- Object prerequisites remain resolved later with `ThingTemplate::m_sourceId`, so both prerequisite kinds now preserve the owning mod identity.

Files changed: both `Generals/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp` and `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingTemplate.cpp`.

Verification: confirmed the overload declaration and both updated parser call sites. In-game verification with colliding Science names across two selected mods remains outstanding.


### AI build lists and script-driven runtime references — source propagation follow-up (2026-12-26)

A focused caller audit found that several native AI and script paths still used name-only lookups even though the corresponding registries were already source-qualified. These paths could bind a faction's AI plan or a script-created unit/ability to a same-named definition from the base game or another selected mod.

Fixed in both `Generals` and `GeneralsMD`:

- `AIPlayer` now resolves build-list structures, team-prototype unit templates, supply/build requests and the stored AI thing template using `m_player->getFusionSourceId()`.
- `AISkirmishPlayer` now resolves initial/rebuild buildings, AI base-defence structures, team-prototype unit templates and rotated base build-list entries using the owning AI player's source.
- `Team::killTeam` resolves the controlling faction's beacon template using the PlayerTemplate source ID.
- Script-created reinforcement transport/unit templates and team-created unit templates use the controlling player's source; unit-bound boobytrap templates use the victim object's source.
- Scripted command-set operations use the owning unit's ThingTemplate source. Team command-button abilities use the controlling faction source.
- Named SpecialPower script actions resolve through the named unit's source; Skirmish special-power actions/conditions resolve through the selected Player's source.
- Script conditions that test object templates resolve against the selected player's source; command-button readiness uses the controlling team's source.
- Buildable-status and team/object target-filter script paths now carry their current script player, unit, or team source where that context is available.

Files changed include both engine variants of `AIPlayer.cpp`, `AISkirmishPlayer.cpp`, `Team.cpp`, `ScriptActions.cpp`, and `ScriptConditions.cpp`.

Remaining script boundary: map-authored global scripts may have no current player or owning object/team. Such source-less script references intentionally retain legacy/base behavior until the map/script loading path itself carries a stable Fusion source identity. The Android GeneralsMD script code contains source-aware Add/RemoveCommandBarButton handling through the current script player; the desktop Generals counterpart still needs parity review. This pass is a targeted caller migration, not proof every script action/condition is source-aware.

Verification: source inspection and API-signature checks only. No C++ compile, Android build, JUnit run, script runtime test, or mixed-mod Skirmish was executed.


### Follow-up: script target filters and desktop/mobile parity review (2026-12-26)

Continued the script caller audit after the first AI/source-context entry:

- Android GeneralsMD now resolves boobytrap templates from the affected unit's source, unit-targeted `ThingTemplate` filters from the acting unit's source, team-target filters from the team's controlling player's source, and `doModifyBuildableStatus` from the current script player's source when available.
- Desktop Generals received the matching current-script-player buildability lookup and unit/team target-filter source propagation for the corresponding paths.
- Team-level command-button script actions now consistently use the controlling player's source, including nearest-enemy/object/building targeting variants.
- The GeneralsMD `doAddCommandBarButton` / `doRemoveCommandBarButton` path already carries current script source through the source-aware ThingTemplate, CommandSet, CommandButton and override APIs. The Generals counterpart still uses legacy unqualified lookups and its GameLogic override API does not expose the same source-qualified overload; keep this as an explicit parity blocker rather than silently claiming desktop parity.

This remains source-level work. No compile or runtime test has been performed. Map scripts without a current player/team/object still have no intrinsic source identity and need a source-aware script-loading context before arbitrary map-authored references can be isolated.


### Zero Hour LAN/GameSpy faction-source transport enabled (2026-12-26)

The faction-source extension (`FS=`) had been added to the shared GameInfo serializer/parser but was incorrectly wrapped in `#if RTS_GENERALS`. That meant the extension was emitted and parsed for the original Generals target while the Zero Hour (`GeneralsMD`) target omitted it, even though Zero Hour is the Fusion target. Removed only the target-specific guards around the optional `FS=` construction, length reservation, append, and parse branch. The existing Generals-vs-Zero-Hour differences in the main options header and other game settings remain guarded as before.

The `FS=` extension now follows the legacy `S=` slot list for both game variants. The parser applies it after the slot list has populated `newSlot`, validates slot bounds, source token presence and occupied-slot state, percent-decodes the stable source identity, and leaves older option strings without `FS=` on the legacy/base path. The serializer reserves the extension's exact length while truncating human names and retains the existing final maximum-length assertion.

Changed: `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`.

Verification: source inspection only. No LAN/GameSpy packet round-trip, mixed-version peer compatibility, packet-limit stress test, native build or Android build has been run. In particular, test maximum-length source IDs and ensure the fixed options buffer cannot be exhausted by the extension before claiming network transport complete.


### Script execution context now preserves owning faction source (2026-12-26)

The caller audit exposed a deeper source-context gap: `ScriptActions` had a `getCurrentPlayer()` source hook, but `runObjectScript()` did not set `m_currentPlayer` from its owning object. In addition, nested `runScript()` and `friend_executeAction()` calls with no explicit team cleared the current player, losing the source identity inherited from the caller.

Fixed in both Generals and GeneralsMD ScriptEngine implementations:

- `runObjectScript()` saves the previous player, binds the object's controlling player for the full script execution, and restores the previous player afterward.
- `runScript()` now inherits the saved caller player when no explicit calling team exists; an explicit team still takes precedence.
- `friend_executeAction()` similarly preserves the enclosing player when called without a team, while explicit team calls use that team's controlling player.

This allows source-aware script actions (including the current-script-player Add/RemoveCommandBarButton and buildable-status paths) to resolve faction-owned definitions during object scripts and nested subroutines, instead of silently falling back to the base namespace.

Files changed: `Generals/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptEngine.cpp` and `GeneralsMD/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptEngine.cpp`.

Verification: source-level call-chain inspection only. No script execution test, native build, Android build, or mixed-mod match has been run. Truly global map scripts with no player/team/object context still need an explicit source identity from the map/script loader.


### Faction-specific AI data and Skirmish build-list isolation (2026-12-26)

A deeper AI audit found that the runtime caller fixes were not sufficient: the AI data registry itself deduplicated `SideInfo` and `SkirmishBuildList` by `Side` string alone. If two selected mods used the same Side label, the later mod could replace the earlier mod's build list and AI tuning values before runtime lookup even began.

Fixed in both Generals and GeneralsMD:

- `AISideInfo` now stores the defining INI Fusion source ID. Parsing matches/reuses a side record only when both Side and source ID match.
- `AISideBuildList` now stores the defining source ID. `TAiData::addFactionBuildList` replaces only an existing record with the same Side and same source, so same-named factions from different mods coexist.
- `parseSideInfo` and `parseSkirmishBuildList` stamp `INI::getSourceId()` on each parsed record.
- `AI::newOverride()` preserves source IDs when cloning side records and faction build lists into override layers.
- AIPlayer and AISkirmishPlayer now choose SideInfo/build lists by both the player's Side and PlayerTemplate Fusion source ID.

Files changed in both engine trees: `Include/GameLogic/AI.h`, `Source/GameLogic/AI/AI.cpp`, `Source/GameLogic/AI/AIPlayer.cpp`, and `Source/GameLogic/AI/AISkirmishPlayer.cpp`.

Scope note: faction-specific SideInfo and SkirmishBuildList records are now source-isolated. Other scalar/global `TAiData` tuning values (for example global build cadence and group behavior) still live in the shared AI data override chain; combinations where two mods require incompatible global AI tuning need explicit preflight conflict reporting or a future per-source global AI-data policy. Do not claim all AI configuration is isolated yet.

Verification: source inspection only. No native compile, Android build, JUnit run, AI Skirmish test, or mixed-mod match has been run.


### AI faction-data fallback policy correction (2026-12-26)

The first AI source-isolation pass made SideInfo/SkirmishBuildList lookup exact-source only. That would leave a mod faction without AI data when it intentionally relies on shared base-game SideInfo or a base Skirmish build list. Added centralized `AI::findSideInfo(side, sourceId)` and `AI::findFactionBuildList(side, sourceId)` helpers in both engine trees. They resolve the exact selected source first, then may fall back only to the untagged base-game record; they never search sibling mod sources. AIPlayer and AISkirmishPlayer now use these helpers instead of duplicating registry traversal.

This preserves shared base AI defaults while keeping same-named side data from another selected mod out of the result. It also guarantees a local mod-specific build list wins over a base record regardless of list traversal order.

Files changed: both `Generals` and `GeneralsMD` `AI.h`, `AI.cpp`, `AIPlayer.cpp`, and `AISkirmishPlayer.cpp`.

Verification: source inspection only; no compile or AI gameplay test.


### LAN options-size fail-safe for Fusion source metadata (2026-12-26)

The `FS=` extension is now enabled for Zero Hour, so its bytes must be counted against the fixed LAN options buffer. A long source path could make the remaining name budget negative; the legacy human-name trimming loop would then continue after the name became empty. Added a zero floor to the remaining budget to prevent that non-terminating loop. After serialization, if the full options string still exceeds the LAN packet limit, `GameInfoToAsciiString` now logs and returns an empty options string instead of handing an oversized buffer to the LAN API. This deliberately fails the lobby options exchange closed rather than truncating/corrupting a faction source or overflowing the fixed packet buffer.

Changed: `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`.

Verification: source inspection only. Stress tests with maximum-length source IDs, multi-player lobbies and actual LAN/GameSpy packets remain outstanding.


### Desktop Generals ControlBar override parity (2026-12-26)

Closed the previously recorded desktop/Android parity gap for script-driven AddCommandBarButton and RemoveCommandBarButton:

- Desktop `GameLogic` now exposes source-qualified set/find ControlBar override overloads. Override keys use the same length-prefixed `GXCB1` source identity format as GeneralsMD, preventing collisions when different mods use the same CommandSet and slot.
- The legacy overloads remain and map to the empty/base source. Legacy save keys without the `GXCB1` marker still load as base-game overrides.
- Save restoration decodes the source identity from the stored override key and resolves the CommandButton in that source namespace.
- Desktop `ScriptActions` now resolves the object template, CommandSet and CommandButton using the current script player's source, and writes/removes the override using the resolved template's source ID.
- The ScriptEngine current-player propagation fix from this audit ensures object scripts and nested subroutines provide the correct player context.

Files changed: `Generals/Code/GameEngine/Include/GameLogic/GameLogic.h`, `Generals/Code/GameEngine/Source/GameLogic/System/GameLogic.cpp`, and `Generals/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`.

Verification: source-level parity inspection only. No C++ compile, Android build, save/load round-trip, or in-game command-bar test has been run.


### GeneralsMD ScriptEngine source-context API parity fix (2026-12-26)

A final declaration/definition parity check found that `getCurrentFusionSourceId() const` was declared in both ScriptEngine headers and implemented in desktop Generals, but its GeneralsMD definition was missing. Added the matching GeneralsMD implementation. It resolves the active PlayerTemplate source first, then the calling object's ThingTemplate source, then the calling team's controlling PlayerTemplate source, and otherwise returns the empty/base source. This closes a potential Android/GeneralsMD linker failure and gives both engine variants the same script-source query behavior.

Changed: `GeneralsMD/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptEngine.cpp`.

Verification: declaration/definition source inspection only. CI is queued/pending; no successful link or Android build has yet been observed.


### Scaled/recolored W3D asset creation now preserves the prototype source (2026-12-26)

The W3D audit found that the ordinary `Create_Render_Obj` path already wrapped `proto->Create()` in `FileFactoryClass::ScopedSource`, but the scaled/HSV-recolored overload did not. That overload can clone a prototype whose nested materials request textures, and those lookups use the current FileFactory source. Without a scope, a mod-owned model could resolve its nested texture/material/animation dependencies against the caller's unrelated source or base namespace.

Added `ScopedSource sourceScope(proto->Get_Source_Id())` immediately before prototype creation in the scaled/recolored `W3DAssetManager::Create_Render_Obj(name, scale, hsv_shift)` implementation for both Generals and GeneralsMD. The scope remains active through unique mesh/material creation and registration of the derived W3D prototype, so `Add_Prototype` tags the generated prototype with the correct source as well.

The shared W3D library already uses source-qualified prototype keys, source-aware texture cache keys, source-aware HAnim keys, source-aware HTree keys, and exact-source-then-base fallback for those resources when a source context is active. The missing source scope was the concrete gap corrected in this pass.

Files changed: `Generals/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp` and `GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`.

Verification: source inspection only. No visual asset test, native build, Android build, or mixed-mod runtime test has been completed.


### Scaled W3D model fallback parity correction (2026-12-26)

While comparing both W3DAssetManager variants, found one additional discrepancy: GeneralsMD's scaled/HSV model path falls back to an untagged base-game prototype when no prototype exists in the active mod source, but desktop Generals returned null after the exact-source lookup. Added the same base-only fallback to desktop Generals. It does not search another selected mod's namespace. The source scope added in the preceding change then follows the actual prototype owner (mod source or base source) while cloning it.

Changed: `Generals/Code/GameEngineDevice/Source/W3DDevice/GameClient/W3DAssetManager.cpp`.

Verification: source inspection only; build and model rendering tests remain outstanding.


### LAN Fusion faction-source extension validation (2026-12-26)

Audited the optional `FS=` extension in `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`. The sender already reserves the exact encoded suffix length while truncating human player names and refuses to publish an options string at or beyond `m_lanMaxOptionsLength`; the extension is appended after the legacy `S=` slot list, so old clients can ignore it.

Hardened the receiver: each slot may now appear at most once in the `FS=` list, and a source token must remain non-empty after percent decoding. Duplicate slot entries and decoded-empty source IDs invalidate the options payload rather than silently applying last-entry-wins or degrading to base-faction lookup. Existing checks for slot range, occupied slot, required fields and non-empty encoded token remain.

Changed: `Core/GameEngine/Source/GameNetwork/GameInfo.cpp`.

Verification: source inspection only. Network interoperability, malformed-packet tests, native build and LAN runtime tests remain outstanding.


### Global AI tuning is now source-isolated (2026-12-26)

A cross-mod audit found that `TAiData` global scalar tuning was still a single last-loaded override chain, even though side-specific `AISideInfo` and faction `AISideBuildList` records already carried source IDs. This meant a later mod could change AI timings, guard scan/chase behavior, formation thresholds, resource thresholds and other global AI parameters used by every faction.

Implemented per-source AI snapshots in both desktop Generals and GeneralsMD:

- `TAiData` now carries its owning Fusion source ID, included in its deterministic CRC.
- `AI::newOverride(sourceId)` clones the most recent snapshot for that exact source, or the base-game snapshot when the source has no prior definition. It links the new snapshot to the previous chain head so snapshots for all loaded sources remain available and reset can discard map overrides while retaining the base snapshot.
- `parseAiDataDefinition` creates a source snapshot not only for explicit override loads but also when parsing switches from one source namespace to another.
- `AI::getAiData(sourceId)` performs exact-source lookup and base-only fallback. `getAiDataForObject(object)` derives the source from the owning ThingTemplate.
- `findSideInfo` and `findFactionBuildList` now query the selected source snapshot rather than only the current chain head. Each source snapshot contains the base defaults plus that source's own side/build-list overrides.
- AIPlayer and AISkirmishPlayer now read timings, resource modifiers, supply safety radius, recruit distance and skirmish-base parameters from their player's faction source.
- Object AIUpdate/DozerAIUpdate, guard/retaliate/tunnel guard states, AI target selection/vision, movement grouping and group formation thresholds now resolve tuning from the source of the owning unit or group member.

Changed in both engine trees: `AI.h`, `AI.cpp`, `AIPlayer.cpp`, `AISkirmishPlayer.cpp`, `AIGroup.cpp`, `AIGuard.cpp`, `AITNGuard.cpp`, `AIStates.cpp`, `Object/Update/AIUpdate.cpp`, and `Object/Update/AIUpdate/DozerAIUpdate.cpp`; GeneralsMD additionally has `AIGuardRetaliate.cpp`.

Verification: source-level call-site and parity inspection only. Native/Android compilation, save/replay CRC validation and mixed-mod skirmish runtime tests are still required. Other AI-adjacent source files were sampled; no remaining unqualified `TheAI->getAiData()` calls were found in the audited AI and AIUpdate implementation set.


### Script attack-priority and cameo lookups now retain source identity (2026-12-26)

The script-engine audit found two more name-only paths that could bind to the wrong mod when different sources define the same ThingTemplate or CommandButton:

- `AttackPriorityInfo::xfer` previously serialized only a ThingTemplate name and restored it with an unqualified lookup. Version 2 now stores the ThingTemplate Fusion source ID alongside each name and restores through the source-aware ThingFactory lookup. Version 1 save data remains readable and resolves through the base/empty source namespace.
- `ScriptEngine::setPriorityThing` now resolves both a single ThingTemplate and each member of an ObjectTypes list using `getCurrentFusionSourceId()`.
- `ScriptActions::doCameoFlash` now resolves the CommandButton in the active script source.
- Desktop Generals' team command target search now resolves the target ThingTemplate using the controlling team's source, matching GeneralsMD.

Changed in both engine trees: `ScriptEngine.cpp` and `ScriptActions.cpp`.

Verification: source-level parity and serialization-layout inspection only. Legacy save/replay load, version-2 round-trip, and in-game script tests remain outstanding.


### Script ObjectTypes lists are now source-qualified (2026-12-26)

The script-engine audit found that mutable `ObjectTypes` lists were still stored and looked up only by list name. Two mods defining or mutating a same-named list could therefore overwrite or reuse each other's object membership, and the list's ThingTemplate helpers performed base-only lookups.

Implemented source ownership in both engine variants:

- `ObjectTypes` stores a Fusion source ID, exposes it, and persists it in snapshot format v2; v1 snapshots remain readable as base-source lists.
- `ScriptEngine::getObjectTypes(name, sourceId)` returns an exact-source list first and only the untagged base list as fallback. It never selects a sibling mod list.
- Script-driven list add/remove resolves the active script source. If a mod mutates a base list, it first copies the base list into a separate source-owned list, then applies the mutation; the base and other mods remain unchanged.
- `setPriorityThing` resolves named ObjectTypes lists in the active script source.
- `isInSet(ThingTemplate*)`, `prepForPlayerCounting` and `canBuildAny` resolve list members in the list's own source namespace.
- ObjectTypes CRC now includes list name, source ID and member names so source-owned list divergence is visible to deterministic multiplayer checksums.

Changed in both engine trees: `Include/GameLogic/ObjectTypes.h`, `Source/GameLogic/Object/ObjectTypes.cpp`, `Include/GameLogic/ScriptEngine.h`, and `Source/GameLogic/ScriptEngine/ScriptEngine.cpp`.

Verification: source-level parity, call-site and snapshot-layout inspection only. Native/Android build, old/new save round-trip and multiplayer script tests remain outstanding.


### AttackPriorityInfo and team attack-priority assignments are source-isolated (2026-12-26)

A deeper script audit found that named attack-priority sets were still keyed only by their display name. Same-named sets from two mods could overwrite each other, and AIUpdate save/load restored a set by name alone.

Implemented in both desktop Generals and GeneralsMD:

- `AttackPriorityInfo` now stores its Fusion source ID. `findAttackInfo(name, sourceId)` resolves exact source first and only the base set as fallback. When a mod mutates a base set, it receives a source-owned copy; copied ThingTemplate priority entries are remapped into that source namespace.
- `setPriorityThing`, `setPriorityKind` and `setPriorityDefault` all use the current script source. `setPriorityKind` applies only to base and current-source templates, never sibling mod templates.
- `getAttackInfo` resolves by source. Named unit/team script actions now pass the unit or controlling team's source.
- `TeamPrototype` stores the attack-priority source beside the name, includes both in CRC and persists the source in snapshot version 3. Older versions load with the legacy empty/base source.
- `AttackPriorityInfo` snapshot version 3 persists the set's source ID; version 2 per-entry ThingTemplate source IDs and version 1 legacy layouts remain supported.
- `AIUpdateInterface` restores a saved attack-priority set using its owning ThingTemplate source, so no additional binary field was needed in the AIUpdate snapshot.

Changed in both engine trees: `ScriptEngine.h`, `ScriptEngine.cpp`, `ScriptActions.cpp`, `Team.h`, `Team.cpp`, and `Object/Update/AIUpdate.cpp`.

Verification: source-level call-site, version-layout and parity inspection only. Native/Android build, legacy save load, new save round-trip and mixed-mod AI runtime tests remain outstanding.


### LAN faction selectors now expose Fusion factions (2026-12-26)

The faction-source audit found that the combined PlayerTemplate selector was enabled for Skirmish but LAN game-option menus still called it in legacy-only mode. Both Generals and GeneralsMD LAN menus now opt into the combined selectable faction list for the local host slot and remote/AI slots. `GameSlot::setPlayerTemplate` already maps the selected combined index back to the corresponding PlayerTemplate and captures its stable Fusion source ID, so the existing `FS=` network extension carries the chosen faction source to peers.

Changed: both `Generals` and `GeneralsMD` `LanGameOptionsMenu.cpp`.

Verification: source-level call-chain inspection only. LAN lobby selection, GameSpy/LAN packet round-trip and mixed-version interoperability remain untested.


### Script lost-object counters are source-qualified (2026-12-26)

The `PlayerLostObjectType` script condition cached previous counts per player but keyed them only by the supplied object-type/list name. Same-named lists from different mod sources could therefore share the previous-count baseline and trigger false lost-object results. `ScriptEngine` now has source-aware object-count accessors; source-owned counters use a length-prefixed `(source ID, name)` key, while base-source counters retain the legacy plain-name key. The condition passes the source ID carried by its resolved `ObjectTypes` list. Old saves with unqualified counter keys continue to load as base-source history; source-owned lists do not borrow that baseline, preventing false transitions when names collide.

Changed in both engine trees: `ScriptEngine.h`, `ScriptEngine.cpp`, and `ScriptConditions.cpp`.

Verification: source-level inspection only. Save/load, script-condition runtime and mixed-mod tests remain outstanding.


### ThingTemplate reskins retain safe base-game fallback (2026-12-26)

The ThingFactory audit confirmed that Object definitions are already isolated by exact `(name, sourceId)` roots and that override chains are source-local. It also found that Fusion `ObjectReskin` used an exact-source-only lookup for its source template. That prevented a mod from intentionally reskinning a base-game object when it did not provide its own same-source copy. The lookup now checks the owning source first and then the untagged base-game namespace, while still never selecting a sibling mod's same-named template. The change is mirrored in Generals and GeneralsMD.

Changed: both `Source/Common/Thing/ThingFactory.cpp` files.

Verification: source-level inspection only; ObjectReskin scenarios require runtime testing.


### Attack-priority CRC uses stable keys, not pointer order (2026-12-26)

A multiplayer determinism review caught a subtle issue in the newly added `AttackPriorityInfo::crc`: `AttackPriorityMap` is keyed by `ThingTemplate*`, so iterating that map directly can produce different ordering on different processes even when the logical priorities match. The CRC now re-keys entries into an ordered map using a length-prefixed `(Fusion source ID, ThingTemplate name)` key and hashes those stable keys plus priority values. This avoids address-dependent checksum divergence. Applied identically in Generals and GeneralsMD.

Verification: source-level deterministic-order review only; multiplayer CRC comparison on two running clients remains pending.


### Final AI global-settings call sites are source-aware (2026-12-26)

A follow-up scan outside the dedicated AI directories found two remaining no-argument `TAiData` reads in each engine: object initialization used global `m_enableRepulsors`, and player-type selection used global `m_forceSkirmishAI`. Both now query the owning object's or player's Fusion source. The targeted scan of `GameLogic/Object`, `GameLogic/AI`, `GameLogic/Object/Update`, and `Common/RTS` found no remaining no-argument `TheAI->getAiData()` calls in those audited source groups.

Changed in both engine trees: `GameLogic/Object/Object.cpp` and `Common/RTS/Player.cpp`.

Verification: static source scan only. Full repository-wide compiler and runtime verification remains pending.


### Script target selection uses the owning faction source (2026-12-26)

A follow-up call-site audit found that nearest-target and booby-trap script actions were still deriving lookup source from the ThingTemplate itself. A mod-owned player can control a base-game fallback unit, so that source is empty even though target selection should prefer the controlling faction's own definitions. Both engine variants now resolve the active script source from the current player, then the calling object's controlling player, before falling back to the object's template or calling team.

- GeneralsMD target-type list lookups in `doMoveUnitTowardsNearest`, `doMoveTeamTowardsNearest`, and `doUseCommandButtonOnNearest` now pass the controlling faction source to `getObjectTypes`.
- GeneralsMD target ThingTemplate and booby-trap lookups use the controlling player's source when available, retaining the original base-template fallback when no player/template is available.
- Desktop Generals `doMoveUnitTowardsNearest` now uses the same controlling-player-first source rule.
- `ScriptEngine::getCurrentFusionSourceId` in both engines now checks the calling object's controlling player before falling back to its ThingTemplate source.

Changed in both engine trees: `ScriptEngine.cpp`; GeneralsMD `ScriptActions.cpp`; desktop Generals `ScriptActions.cpp`.

Verification: source-level call-site and parity review only. Target selection, booby-trap behavior, save/load and mixed-mod runtime tests remain outstanding.


### Runtime upgrade and script target lookup follow-up (2026-12-26)

The continued script call-site audit found additional source leaks:

- Desktop `doUnitReceiveUpgrade` now resolves the UpgradeTemplate from the unit owner's faction source (with ThingTemplate source fallback when no controlling player exists), matching the source-aware GeneralsMD implementation.
- Both engines' script execution source resolver now checks the current player, then the calling object's controlling player, then the calling object's template, and finally the calling team. This handles base-game fallback units owned by a mod faction.
- GeneralsMD nearest-target script actions now pass the controlling faction source to ObjectTypes list lookup and resolve target/booby-trap ThingTemplates from the controlling faction namespace.
- Desktop `doMoveUnitTowardsNearest` now resolves the target from the controlling faction namespace as well.

Changed in both engine trees: `ScriptEngine.cpp`; desktop `ScriptActions.cpp`; GeneralsMD `ScriptActions.cpp`.

Verification: source-level call-site review only. Native/Android build, upgrade grants, target selection and mixed-mod runtime tests remain outstanding.


### Runtime upgrade grants now follow the owning faction source (2026-12-26)

The runtime upgrade caller audit found several paths that still used only the ThingTemplate source or an unqualified base lookup. A base-game unit controlled by a Fusion faction could therefore receive the base upgrade instead of the selected mod's same-named upgrade. Upgrade resolution now prefers the non-empty controlling player's Fusion source and falls back to the unit/producer ThingTemplate source when the controller is absent or base-owned. This is applied to both `GrantUpgradeCreate` callbacks, `UpgradeDie`, ObjectGrantUpgrade map properties and the `doUnitReceiveUpgrade` script action in Generals and GeneralsMD. `UpgradeCenter::findUpgrade(name, sourceId)` still permits only same-source then base fallback, never sibling-mod fallback.

Verification: source-level call-site inspection only. Native/Android build, player-upgrade application and mixed-mod runtime tests remain pending.


### Team-scoped target lists and non-empty script source precedence (2026-12-26)

A second pass found that two GeneralsMD team actions were looking up `ObjectTypes` using an unrelated local `obj` rather than the team's controlling faction. `doMoveTeamTowardsNearest` and `doTeamUseCommandButtonOnNearestObjectType` now resolve the list using the team controller's source ID. The unit-scoped `doMoveUnitTowardsNearest` correctly retains the unit owner's source.

The script context resolver in both engine trees now prefers a non-empty source in this order: current player, calling object's controlling player, calling team's controlling player, then calling object's ThingTemplate. This avoids an empty neutral/base-player source masking the mod source of the active team or unit.

Verification: source-level review of all `getObjectTypes` call sites in both engine trees. No native build or mixed-mod runtime test has been completed.


### Team-scoped script target lists use the team faction source (2026-12-26)

A final review of the GeneralsMD script-action paths corrected two team-scoped `ObjectTypes` list lookups. `doMoveTeamTowardsNearest` and `doTeamUseCommandButtonOnNearestObjectType` now resolve the list from the controlling team's faction source, not a local object variable. This is important for same-named lists and also removes a stale reference to an unrelated `obj` from the team command-button action. Unit-scoped `doMoveUnitTowardsNearest` continues to use its unit owner's source. The desktop Generals implementation uses direct ThingTemplate lookups for these paths and was already using the team source.

Changed: `GeneralsMD/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`.

Verification: source-level scope and lookup inspection only. Native/Android build and runtime script tests remain outstanding.


### Legacy TeamPrototype snapshot reset

TeamPrototype snapshot loading now explicitly clears the attack-priority name when reading pre-version-2 saves, and clears the source ID for pre-version-3 saves. This prevents a reused prototype from retaining stale source metadata when loading older snapshots. Both Generals and GeneralsMD implementations were updated; runtime legacy-save validation remains pending.


### Desktop Generals object-list script parity

The desktop Generals implementation previously handled only a direct ThingTemplate name in three nearest-target actions, while GeneralsMD also supported source-owned ObjectTypes lists. Desktop Generals now resolves the requested target as a ThingTemplate first and, if absent, resolves it as an ObjectTypes list using the controlling team's or unit's Fusion source. It evaluates list members using the same-map and trigger/command-target filters and selects the nearest valid candidate. This closes a behavioral gap for mod scripts that use named target lists and keeps list resolution isolated to the active faction source.

Changed: `Generals/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`.

Verification: source-level review only. The Android build workflow triggered by the first commit was queued at the time checked; its run targets the earlier commit, not the latest follow-up. No successful native/Android build or mixed-mod runtime test is claimed.


### ThingTemplate and ObjectTypes namespace audit

The follow-up audit of ThingFactory::parseObjectDefinition confirms that a mod-owned object with the same name as a base object is created in its own source namespace rather than attached to the base override chain. Subsequent overrides are found only with findTemplateInSource, and newOverride extends that exact source-owned template. ObjectReskin preserves the destination template's source ID during copyFrom; its source lookup prefers the same mod and permits only base fallback. newTemplate similarly initializes from the source-owned DefaultThingTemplate when present, otherwise the base default, then explicitly restores the new template's source ID.

The build-variation lookup for source-owned objects is deliberately strict (findTemplateExact), preventing a same-named sibling mod variant from being selected. Missing source-owned variants are not silently replaced by another mod's variant.

ObjectTypes lists are also source-owned: lookup prefers exact source then untagged base only; script mutations clone base list contents into a source-owned list before editing; membership/counting resolves ThingTemplates in the list's source namespace; and snapshot version 2 persists the source ID. This was verified in both engine trees.

A defensive correction was made in the new desktop Generals team command-button list path: it now always returns when no valid target is found before issuing the group command, avoiding a possible null target in retail-compatible builds.

Changed: Generals/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp.

Verification: static source inspection and Generals/GeneralsMD parity review only. No compiler, Android package, or mixed-mod runtime test has completed.


### ThingTemplate source-owned override roots (2026-12-26)

A source-isolation audit found a critical inheritance gap in `ThingFactory::parseObjectDefinition` in both engine trees. When a Fusion mod first overrode a base-game object name, the parser created a new template from `DefaultThingTemplate` rather than copying the base object's effective definition. That could drop inherited base properties for partial INI overrides. The parser now creates a source-owned template, copies the final base-game ThingTemplate values into it, resets the copied Overridable chain so the new source root cannot mutate or inherit later base overrides, marks the private root for normal override cleanup, and then applies the mod's INI fields. Existing same-source definitions continue to use their own override chain; full source-owned definitions still start from the source default template.

Changed in both engines: `Generals/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp` and `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp`.

Verification: source-level parity review only. A cast from the Overridable final-override pointer to ThingTemplate was made explicit. Native/Android compilation and mixed-mod runtime tests remain required.


### Default and ObjectReskin override-chain detachment (2026-12-26)

A deeper ThingFactory audit found two related template-copy hazards in both engine variants:

- `ThingFactory::newTemplate` previously copied the default template object wholesale, including its `Overridable` chain state. A source-owned template could therefore retain a pointer into the base/default override chain. New templates now copy the effective final default values and immediately call `resetOverrideState()` before receiving their own ID, name and source ID.
- `ObjectReskin` previously copied from the root returned by source-aware lookup. If that source template had later overrides, the reskin could miss its effective values. It now copies from the resolved template's final override while preserving the destination template's own identity and Fusion source ID through `ThingTemplate::copyFrom`.

Together with the preceding source-owned partial-override clone, these changes keep base/default, source-owned and reskinned ThingTemplate override chains independent while preserving the effective inherited values.

Changed in both engines: `Generals/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp` and `GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp`.

Verification: source-level parity review only. Native/Android build, ObjectReskin scenarios, map.ini overrides and mixed-mod runtime tests remain outstanding.


### ObjectReskin override lifetime preservation

A follow-up lifecycle check found that ThingTemplate::copyFrom also copies the Overridable bookkeeping flags. In an ObjectReskin parse, copying the final source template could therefore clear the destination's m_isOverride flag (or inherit its bookkeeping state), causing a temporary map/source override to survive ThingFactory::reset() or otherwise be cleaned up incorrectly. After copying effective reskin values, both engine variants now detach the copied override state and explicitly mark the destination as an override exactly when the current INI load type is INI_LOAD_CREATE_OVERRIDES. This preserves the destination's own lifetime and chain ownership while retaining the source template's effective data.

Changed in both engines: Generals/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp and GeneralsMD/Code/GameEngine/Source/Common/Thing/ThingFactory.cpp.

Verification: source-level lifecycle review only. Map reload/reset, ObjectReskin, native/Android build and mixed-mod runtime tests remain outstanding.


### Android link-stage fix: named SpecialPower waypoint action parity

The Android Vulkan link exposed a missing desktop Generals implementation for `ScriptActions::doNamedFireSpecialPowerAtWaypoint`: the action dispatcher and header declaration existed, but only GeneralsMD defined the function. Added the desktop implementation matching the GeneralsMD behavior, including source-aware SpecialPower lookup using the controlling faction source and ThingTemplate source fallback. This resolves the undefined symbol reported while linking `GeneralsMD/Code/Main/libmain.so` only if the desktop and MD code paths are both compiled as configured; Android build must be rerun to verify.

Changed: `Generals/Code/GameEngine/Source/GameLogic/ScriptEngine/ScriptActions.cpp`.

Verification: the previous Android run reached the final `libmain.so` link and failed on this single reported undefined symbol. This correction is source-level only until a new workflow run completes.
