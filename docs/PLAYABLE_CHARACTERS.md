# Playable Character Controller Foundation

This branch introduces the first shared character-selection and player-simulation layer for PaperBoat.

## Roster

The controller roster includes Mario, Peach, Shy Guy, Daisy, Wario, Waluigi, Yoshi, Birdo, and Pauline. Character IDs are stable enum values; each definition supplies a display name, ability ID, movement speed, acceleration, jump velocity, and ability cooldown.

## API

- `CharacterSelection` stores one selection for each of the four supported player slots and rejects invalid slots or character IDs.
- `PlayerController` owns a deterministic, fixed-step-friendly player state: position, velocity, facing, grounded state, tick counter, and ability cooldown.
- `PlayerInput` accepts a compact button mask suitable for mapping keyboard, controller, or touch input at the platform boundary.
- `GetCharacterDefinition` and `GetCharacterRoster` provide stable character metadata for a future selection UI.

Call `PlayerController::Tick` at the simulation cadence (60 Hz is the intended cadence). The controller clamps unusually large frame deltas and ignores invalid time steps.

## Ability boundary

Each character has a distinct `AbilityId`. Ability activation is exposed as a one-tick `abilityActive` signal, and the current character's ability is available through `GetAbility()`. Wario's charge, Waluigi's feint movement, Yoshi's airborne flutter, and Shy Guy/Daisy's burst movement have basic controller-side movement responses. Projectile, healing, hit detection, combat effects, character animations, and audiovisual effects must be implemented by the game-world integration layer; this foundation does not fake those systems.

## Integration status

This is a portable controller and selection foundation with automated unit coverage. It is not yet wired into PaperBoat's existing in-world player actor, pause/menu UI, touch controls, or online authoritative input/state messages. Those integrations are the next stage before any character can be described as selectable and playable in the shipped iPad app.

## Tests

The `PaperboatCharacterControllerTests` CMake target covers roster size, valid and invalid selection, movement, jumping, Yoshi's flutter response, Wario's charge response, cooldown handling, and invalid delta-time rejection. The iOS CI workflow builds this target and runs it through CTest.
