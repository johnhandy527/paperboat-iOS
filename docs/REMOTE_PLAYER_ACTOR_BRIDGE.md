# Remote player actor bridge

This change adds the first engine-facing boundary for network-owned player slots without reusing or mutating the legacy single-player `gPlayerStatus`.

## Interface

`src/port/world/RemotePlayerActors.hpp` defines `PaperBoat::World::RemotePlayerActor` and the registry API:

- `ApplyRemoteCharacterSelection` applies a peer's selected character at its effective tick.
- `ApplyRemotePlayerInput` stores a peer input frame indexed by its simulation tick.
- `ConsumeRemotePlayerInput` returns only the exact requested tick; a 32-frame ring buffer preserves a small window of out-of-order simulation consumption.
- `GetRemotePlayerActor` exposes the slot's active state and selected character.
- C ABI wrappers are provided for legacy C engine modules.

The registry rejects invalid slots/character IDs and older input ticks. It is intentionally not a second physics engine: world transforms, collision, interaction, and rendering remain the responsibility of the existing engine. A subsequent engine-render/update patch must create and update visible world entities from this interface.

## UI and relay

The iOS Online Room window now exposes a character selector for the local room slot. It sends a tick-stamped selection message through the room WebSocket. The Apple relay client decodes incoming PBMC envelopes, validates session identity, ignores its own sender ID, and dispatches remote selection/input messages into the actor registry. Room-state messages continue to update connection status.

The public `SendPlayerInput` transport API is available for the engine input sampler to call with each local simulation frame. This patch does not yet wire it to the legacy input poller because the current game loop only populates controller slot zero and has no authoritative multiplayer simulation tick/input-slot mapping. It therefore does not claim remote movement, visible remote avatars, or a playable two-player session.

## Validation

`RemotePlayerActorsTests` covers selection, invalid/stale updates, tick-specific input consumption, and reset. The iOS CI workflow builds and runs this test with the protocol and controller tests. Device relay testing remains required.
