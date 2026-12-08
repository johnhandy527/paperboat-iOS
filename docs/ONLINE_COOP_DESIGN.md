# PaperBoat Online Co-op (iOS)

Status: cross-platform implementation in progress. This document describes the intended PC-to-iPad co-op milestone; it does not claim that online play is already playable.

## Selected product decisions

- Platforms: iOS/iPadOS paired with one desktop client (Windows, macOS, or Linux).
- Session: exactly two players over the public internet: one iOS/iPadOS peer and one desktop peer, invited with a short room code.
- Roles: Player 1 is the host and Player 2 is the guest. The host is authoritative for game progression; the guest submits supported gameplay input/partner intents.
- ROM handling: each player supplies their own legally obtained ROM locally. ROMs and extracted game archives must never be uploaded to the room service.

## What "partner" means in the first playable milestone

Paper Mario 64 does not have a second independently roaming player character in its original rules. The initial co-op design therefore assigns Player 2 partner-specific commands rather than pretending a companion can freely move around the overworld.

- Overworld: Player 1 controls Mario movement. Player 2 can request partner abilities/actions when the current partner and game state allow them.
- Battles: Player 1 controls Mario's turn actions; Player 2 controls the partner's turn action. The game must still enforce original action windows, FP costs, badges, status effects, and turn order.
- Menus, dialogue, transitions, cutscenes, and save/load are host-authoritative in the MVP. Both clients receive the resulting state/transition.
- A later experimental mode may let the partner player control a separate avatar, but that requires new game rules, collision, camera, and animation work and is explicitly out of scope for the first milestone.

## Network architecture

Use a small authenticated room service and a relay transport for internet sessions. Do not rely on direct peer-to-peer connectivity; mobile carrier NAT and home routers make that unreliable.

1. iOS client asks the service to create a room.
2. Service returns a high-entropy, short-lived room code and a room credential.
3. Guest joins with the code; service exchanges per-client session credentials.
4. Clients exchange versioned gameplay messages through the relay.
5. Host is authoritative for game progression and publishes periodic checkpoints. Guest sends partner intent commands; host validates each command against the current game state before applying it.
6. Disconnects pause the co-op session. Rejoin is allowed only while the host session and checkpoint remain available.

The room service must not receive ROM data, save files, or extracted assets. Credentials must be scoped to one room, expire, and never be written to logs.

## Initial message envelope

All messages are versioned and bounded in size. Use a monotonically increasing sequence number per sender and reject stale, malformed, oversized, or unexpected messages.

| Message | Direction | Purpose |
| --- | --- | --- |
| hello | both | Protocol version, client build, role request |
| room_state | service to both | Room membership and readiness |
| partner_command | guest to host | Partner action identifier and command sequence |
| game_checkpoint | host to guest | Approved synchronization snapshot/version |
| pause / resume | host to both | Session pause state |
| leave | both | Graceful room departure |
| error | service/host to client | Stable error code; no secrets |

The envelope should include protocol_version, message_type, room_session_id, sender_id, and sequence. Payload schemas must be defined per message type; never deserialize arbitrary C++ objects or trust client-supplied game state.

## Cross-platform room behavior

- Private rooms accept exactly one iOS/iPadOS peer and one desktop peer; a third member is rejected. Same-platform pairs are rejected.
- Automatic matchmaking pairs one iOS/iPadOS peer with one desktop peer using the same shared compatibility identifier. Platform-specific build identifiers may differ.
- Each peer receives a stable player index for the life of the room (host index 0; guest index 1). Room-state messages advertise membership and capacity 2.
- The relay forwards each authenticated peer frame to the other connected peer. The service validates identity, sequence, protocol, role, platform family, and shared compatibility ID; the game host remains responsible for gameplay validation.

## Implementation milestones

### M0 — repository and build baseline
- Keep the existing iOS toolchain and unsigned IPA workflow intact.
- Build/test the untouched iOS target before networking changes.
- Add co-op architecture documentation and track implementation separately.

### M1 — transport and room lifecycle
- Select and integrate a transport compatible with the existing CMake/iOS toolchain.
- Implement create/join/leave, room code expiry, reconnect policy, and protocol version negotiation.
- Add unit tests for message encoding/decoding and malformed input.

### M2 — game integration
- Locate the decomp hooks for partner abilities and battle action selection.
- Add a partner-command adapter that validates availability and applies commands on the host.
- Publish checkpoints at safe game boundaries; do not attempt to synchronize arbitrary memory or frame-by-frame state.

### M3 — iOS UX and end-to-end tests
- Add Online: Create Room / Join Room / Leave Room UI.
- Show connection state, partner role, latency, and pause/reconnect status.
- Test PC-to-iPad matchmaking and relay fan-out with one simulated iOS peer and one simulated desktop peer; same-platform matchmaking must be rejected.
- Produce an unsigned IPA artifact; installation still requires a compatible sideloading/signing workflow.

## Risks and open engineering decisions

- Transport choice must be verified against current libultraship/SDL dependencies and iOS packaging before it is added. Avoid introducing a server SDK into the game binary until licensing, iOS support, and build reproducibility are checked.
- The game is not designed for two simultaneous human-controlled roles. Partner action hooks must be mapped in the decomp before promising battle co-op.
- Save ownership and conflict resolution are not solved by networking. The host's save remains canonical for the first milestone; guest saves are not overwritten.
- The relay service needs deployment, abuse limits, room expiry, and operational ownership. No service credentials belong in the repository.
- The repository's current iOS build instructions are the source of truth for the baseline; an IPA build is not equivalent to App Store signing.

## Acceptance criteria for the first playable co-op prototype

- One simulated iOS peer and one simulated desktop peer can be paired; same-platform peers and incompatible compatibility IDs are rejected.
- Both clients agree on room membership, stable player indices, platform identity, and protocol version.
- Relay forwarding reaches the other peer without echoing a frame to its sender.
- A guest can submit a supported partner intent; the host validates and applies it once.
- A disconnected guest can rejoin with its room-scoped credential and recover from a host checkpoint.
- No ROM, game asset archive, or save data is sent to the service.
- Existing single-player iOS gameplay and unsigned IPA build remain functional.
