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
