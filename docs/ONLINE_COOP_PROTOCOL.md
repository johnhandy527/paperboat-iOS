# PaperBoat Online Co-op Protocol (v1)

This document specifies the first client-side wire frame. It is a transport-neutral
binary envelope; it does not implement room creation, authentication, relay
connections, payload schemas, or gameplay synchronization by itself.

## Frame format

All integer fields are unsigned and encoded in network byte order (big-endian).
A frame is exactly one header followed by its payload. No trailing bytes are allowed.

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | Magic bytes: ASCII PBMC |
| 4 | 2 | Protocol version (currently 1) |
| 6 | 1 | Message type |
| 7 | 1 | Reserved flags; must be zero |
| 8 | 16 | Room session identifier |
| 24 | 16 | Sender identifier |
| 40 | 8 | Per-sender monotonically increasing sequence |
| 48 | 4 | Payload length in bytes |
| 52 | variable | Message-specific payload |

The maximum payload is 65,536 bytes. The current client codec rejects unsupported
versions, unknown message types, zero identifiers, sequence zero, nonzero reserved
flags, oversized payloads, truncated frames, and frames with trailing bytes.

## Message type values

| Value | Name | Direction | Intent |
| ---: | --- | --- | --- |
| 1 | Hello | both | Protocol/build/role negotiation after room credentials are issued |
| 2 | RoomState | service to both | Membership and readiness |
| 3 | PartnerCommand | guest to host | Partner action intent; never a client-authored game-state mutation |
| 4 | GameCheckpoint | host to guest | Approved synchronization snapshot at a safe game boundary |
| 5 | Pause | host to both | Pause the co-op session |
| 6 | Resume | host to both | Resume the co-op session |
| 7 | Leave | both | Graceful room departure |
| 8 | Error | service/host to client | Stable non-secret error code |
| 9 | CharacterSelection | both | Character choice for the sender's player slot at an effective simulation tick |
| 10 | PlayerInput | both | Tick-stamped button and analog input for the sender's player slot |

## Security and authority rules

- The room service issues high-entropy, short-lived room codes and room-scoped
  credentials. Credentials must not be logged or committed.
- The relay authenticates each connection and binds its sender identifier to the
  authenticated credential; the client-supplied sender field is not proof of identity.
- The host validates sender role, sequence freshness, current game phase, partner
  availability, FP cost, badge effects, status effects, and action timing before
  applying a partner command.
- Reject duplicate or stale sequences. Sequence tracking is per authenticated sender
  and room session.
- Do not deserialize arbitrary C++ objects or trust guest-supplied game state.
- ROMs, extracted assets, save files, and raw process memory are never relay payloads.
- Checkpoints are emitted only at explicitly supported safe boundaries and are
  validated before use. This protocol does not define a save-state transfer.

## Implementation status

src/port/online/CoopProtocol.* implements only the envelope encoder/decoder.
The iOS client has typed character-selection and player-input payload codecs; the room service now accepts and relays message types 9 and 10 for the authenticated two-peer PC-to-iPad room. The desktop transport, authoritative game-thread integration, checkpoint recovery, and end-to-end playability remain incomplete. No playable online session is claimed.
