# PaperBoat room service and internet relay

This service implements the authenticated two-player room lifecycle and binary relay for PaperBoat's v1 PBMC protocol.

## Run locally

```sh
cd services/roomd
go mod tidy
go test ./...
LISTEN_ADDR=:8080 go run .
```

Create a room with POST /v1/rooms. Join with POST /v1/rooms/{code}/join. Both responses contain a distinct 256-bit room-scoped bearer token. The token is returned once and stored only as a SHA-256 hash by the service. Keep it in memory on the client and authenticate the WebSocket upgrade at relay_url with Authorization: Bearer <token>.

The relay accepts binary PBMC frames, verifies the session and sender IDs against the authenticated peer, enforces monotonic per-peer sequences and role-specific message directions, and forwards frames to the other room member. Service-generated room_state frames report membership.

## API

- POST /v1/rooms — create a private room; creator is host.
- POST /v1/matchmaking/queue — enter the cross-platform queue with `platform`, `compatibility_id`, and `client_build`.
- GET /v1/matchmaking/status — poll an authenticated matchmaking ticket.
- POST /v1/matchmaking/cancel — cancel a waiting ticket.
- POST /v1/rooms/{code}/join — join an open room as guest.
- POST /v1/rooms/{code}/leave — authenticated leave.
- GET /v1/relay — authenticated WebSocket relay.
- GET /healthz — liveness check.

Matchmaking requires a platform (`ios`, `windows`, `macos`, or `linux`), a shared `compatibility_id`, and a platform-specific `client_build`. It pairs only one iOS player with one desktop player; same-platform pairs are never matched. Desktop and iOS build strings may differ, but their compatibility IDs must match. The desktop receives the host role and iPad receives the guest role. The service creates a private authenticated room and returns each player their own relay credential. Waiting tickets expire after two minutes and can be cancelled. Matchmaking state is in-memory and shares the service single-replica deployment constraint. Room codes use a 32-character alphabet (40 bits of entropy), are case-insensitive, and can be joined for ten minutes. Credentials are 256-bit random values. Rooms expire after two hours. ROMs, extracted assets, saves, and process memory are never accepted by an HTTP endpoint or persisted by the service.

## Deployment and security

Deploy one instance behind a TLS-terminating reverse proxy or managed HTTPS ingress. The service uses in-memory room state, so run exactly one replica until a shared transactional store and cross-instance relay are implemented. Do not expose plain HTTP publicly. Set LISTEN_ADDR to the container listener (default :8080); forward WebSocket upgrades and use a suitable idle timeout. Ensure edge access logs never record Authorization headers and rate-limit room creation and joining.

The room token authenticates a room participant; it is not a user account or identity provider. The host remains authoritative for game-state decisions. The service validates transport identity, not partner-action availability or game state. This is not yet a playable multiplayer implementation.
