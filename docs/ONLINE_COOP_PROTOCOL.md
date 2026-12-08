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

## Cross-language conformance vector

The C++ client codec and Go relay parser must accept and produce the same bytes.
This fixed v1 vector represents a guest `PartnerCommand` with session ID
`11 00…00`, sender ID `22 00…00`, sequence 7, and payload
`01 02 03 FE`:

```text
50 42 4D 43 00 01 03 00
11 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
22 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 07 00 00 00 04 01 02 03 FE
```

Both implementations include a test that compares against this exact vector.
Changing field offsets, integer byte order, message values, or header size
requires a protocol-version change and updated conformance tests.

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
The next required pieces are typed payload codecs and tests, an authenticated room
service/relay, a transport adapter, room lifecycle UI, and game-thread integration.
No online session is playable until those pieces are implemented and tested.
