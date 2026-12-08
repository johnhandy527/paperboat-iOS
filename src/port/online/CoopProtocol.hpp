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
};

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
