#include "CoopProtocol.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace PaperBoat::Online {
namespace {

    constexpr std::array<std::uint8_t, 4> Magic { 'P', 'B', 'M', 'C' };
    constexpr std::uint8_t ReservedFlags = 0;

    bool IsKnownMessageType(std::uint8_t value) {
        return value >= static_cast<std::uint8_t>(MessageType::Hello)
            && value <= static_cast<std::uint8_t>(MessageType::PlayerInput);
    }

    bool IsNonZero(const std::array<std::uint8_t, 16>& value) {
        return std::any_of(value.begin(), value.end(), [](std::uint8_t byte) { return byte != 0; });
    }

    void WriteU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
        out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
        out.push_back(static_cast<std::uint8_t>(value & 0xff));
    }

    void WriteU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
        out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xff));
        out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xff));
        out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
        out.push_back(static_cast<std::uint8_t>(value & 0xff));
    }

    void WriteU64(std::vector<std::uint8_t>& out, std::uint64_t value) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
        }
    }

    std::uint16_t ReadU16(std::span<const std::uint8_t> data, std::size_t offset) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(data[offset]) << 8) | static_cast<std::uint16_t>(data[offset + 1])
        );
    }

    std::uint32_t ReadU32(std::span<const std::uint8_t> data, std::size_t offset) {
        return (static_cast<std::uint32_t>(data[offset]) << 24) | (static_cast<std::uint32_t>(data[offset + 1]) << 16)
            | (static_cast<std::uint32_t>(data[offset + 2]) << 8) | static_cast<std::uint32_t>(data[offset + 3]);
    }

    std::uint64_t ReadU64(std::span<const std::uint8_t> data, std::size_t offset) {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            value = (value << 8) | data[offset + i];
        }
        return value;
    }

} // namespace

bool EncodeEnvelope(const Envelope& envelope, std::vector<std::uint8_t>& output) {
    output.clear();
    const auto type = static_cast<std::uint8_t>(envelope.type);
    if (envelope.protocolVersion != ProtocolVersion || !IsKnownMessageType(type) || envelope.sequence == 0
        || !IsNonZero(envelope.sessionId) || !IsNonZero(envelope.senderId) || envelope.payload.size() > MaxPayloadBytes
        || envelope.payload.size() > std::numeric_limits<std::uint32_t>::max())
    {
        return false;
    }

    output.reserve(WireHeaderBytes + envelope.payload.size());
    output.insert(output.end(), Magic.begin(), Magic.end());
    WriteU16(output, envelope.protocolVersion);
    output.push_back(type);
    output.push_back(ReservedFlags);
    output.insert(output.end(), envelope.sessionId.begin(), envelope.sessionId.end());
    output.insert(output.end(), envelope.senderId.begin(), envelope.senderId.end());
    WriteU64(output, envelope.sequence);
    WriteU32(output, static_cast<std::uint32_t>(envelope.payload.size()));
    output.insert(output.end(), envelope.payload.begin(), envelope.payload.end());
    return true;
}

bool DecodeEnvelope(std::span<const std::uint8_t> frame, Envelope& output) {
    if (frame.size() < WireHeaderBytes || !std::equal(Magic.begin(), Magic.end(), frame.begin())) {
        return false;
    }

    const std::uint16_t version = ReadU16(frame, 4);
    const std::uint8_t type = frame[6];
    const std::uint8_t flags = frame[7];
    const std::uint64_t sequence = ReadU64(frame, 40);
    const std::uint32_t payloadBytes = ReadU32(frame, 48);

    if (version != ProtocolVersion || !IsKnownMessageType(type) || flags != ReservedFlags || sequence == 0
        || payloadBytes > MaxPayloadBytes || frame.size() != WireHeaderBytes + static_cast<std::size_t>(payloadBytes))
    {
        return false;
    }

    Envelope decoded;
    decoded.protocolVersion = version;
    decoded.type = static_cast<MessageType>(type);
    std::copy_n(frame.begin() + 8, decoded.sessionId.size(), decoded.sessionId.begin());
    std::copy_n(frame.begin() + 24, decoded.senderId.size(), decoded.senderId.begin());
    decoded.sequence = sequence;
    if (!IsNonZero(decoded.sessionId) || !IsNonZero(decoded.senderId)) {
        return false;
    }
    decoded.payload.assign(frame.begin() + WireHeaderBytes, frame.end());
    output = std::move(decoded);
    return true;
}

bool EncodeCharacterSelection(const CharacterSelectionMessage& message, std::vector<std::uint8_t>& output) {
    output.clear();
    if (message.playerIndex >= MaxNetworkPlayers || message.characterId > MaxCharacterId) {
        return false;
    }
    output.push_back(message.playerIndex);
    output.push_back(message.characterId);
    WriteU32(output, message.effectiveTick);
    return true;
}

bool DecodeCharacterSelection(std::span<const std::uint8_t> payload, CharacterSelectionMessage& output) {
    if (payload.size() != 6 || payload[0] >= MaxNetworkPlayers || payload[1] > MaxCharacterId) {
        return false;
    }
    CharacterSelectionMessage decoded;
    decoded.playerIndex = payload[0];
    decoded.characterId = payload[1];
    decoded.effectiveTick = ReadU32(payload, 2);
    output = decoded;
    return true;
}

bool EncodePlayerInput(const PlayerInputMessage& message, std::vector<std::uint8_t>& output) {
    output.clear();
    if (message.playerIndex >= MaxNetworkPlayers) {
        return false;
    }
    output.push_back(message.playerIndex);
    WriteU16(output, message.buttons);
    output.push_back(static_cast<std::uint8_t>(message.stickX));
    output.push_back(static_cast<std::uint8_t>(message.stickY));
    WriteU32(output, message.tick);
    return true;
}

bool DecodePlayerInput(std::span<const std::uint8_t> payload, PlayerInputMessage& output) {
    if (payload.size() != 9 || payload[0] >= MaxNetworkPlayers) {
        return false;
    }
    PlayerInputMessage decoded;
    decoded.playerIndex = payload[0];
    decoded.buttons = ReadU16(payload, 1);
    decoded.stickX = static_cast<std::int8_t>(payload[3]);
    decoded.stickY = static_cast<std::int8_t>(payload[4]);
    decoded.tick = ReadU32(payload, 5);
    output = decoded;
    return true;
}

} // namespace PaperBoat::Online
