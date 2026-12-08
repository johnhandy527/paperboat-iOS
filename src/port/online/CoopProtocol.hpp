#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace PaperBoat::Online {

inline constexpr std::uint16_t ProtocolVersion = 1;
inline constexpr std::size_t MaxPayloadBytes = 64 * 1024;
inline constexpr std::size_t WireHeaderBytes = 52;

using SessionId = std::array<std::uint8_t, 16>;
using PeerId = std::array<std::uint8_t, 16>;

enum class MessageType : std::uint8_t {
    Hello = 1,
    RoomState = 2,
    PartnerCommand = 3,
    GameCheckpoint = 4,
    Pause = 5,
    Resume = 6,
    Leave = 7,
    Error = 8,
    CharacterSelection = 9,
    PlayerInput = 10,
};

// Tick-stamped gameplay payloads. These are serialized independently of the
// envelope so host and guest use the same deterministic wire representation.
inline constexpr std::size_t MaxNetworkPlayers = 2;
inline constexpr std::uint8_t MaxCharacterId = 10;

struct CharacterSelectionMessage {
    std::uint8_t playerIndex = 0;
    std::uint8_t characterId = 0;
    std::uint32_t effectiveTick = 0;
};

struct PlayerInputMessage {
    std::uint8_t playerIndex = 0;
    std::uint16_t buttons = 0;
    std::int8_t stickX = 0;
    std::int8_t stickY = 0;
    std::uint32_t tick = 0;
};

bool EncodeCharacterSelection(const CharacterSelectionMessage& message, std::vector<std::uint8_t>& output);
bool DecodeCharacterSelection(std::span<const std::uint8_t> payload, CharacterSelectionMessage& output);
bool EncodePlayerInput(const PlayerInputMessage& message, std::vector<std::uint8_t>& output);
bool DecodePlayerInput(std::span<const std::uint8_t> payload, PlayerInputMessage& output);

struct Envelope {
    std::uint16_t protocolVersion = ProtocolVersion;
    MessageType type = MessageType::Hello;
    SessionId sessionId{};
    PeerId senderId{};
    std::uint64_t sequence = 0;
    std::vector<std::uint8_t> payload;
};

bool EncodeEnvelope(const Envelope& envelope, std::vector<std::uint8_t>& output);
bool DecodeEnvelope(std::span<const std::uint8_t> frame, Envelope& output);

} // namespace PaperBoat::Online
