#pragma once

#include "CoopProtocol.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace PaperBoat::Online {

// Versioned deterministic state payload carried by MessageType::GameCheckpoint.
// The engine adapter owns the meaning/serialization of stateBytes; this layer
// enforces a stable envelope, bounded size, scene identity, tick and digest.
inline constexpr std::uint16_t CheckpointSchemaVersion = 1;
inline constexpr std::size_t StateHashBytes = 32;
inline constexpr std::size_t CheckpointHeaderBytes = 52;
inline constexpr std::size_t MaxCheckpointStateBytes = MaxPayloadBytes - CheckpointHeaderBytes;

struct GameCheckpoint {
    std::uint16_t schemaVersion = CheckpointSchemaVersion;
    std::uint32_t simulationTick = 0;
    std::uint32_t sceneId = 0;
    std::array<std::uint8_t, StateHashBytes> stateHash{};
    std::vector<std::uint8_t> stateBytes;
};

bool EncodeGameCheckpoint(const GameCheckpoint& checkpoint, std::vector<std::uint8_t>& output);
bool DecodeGameCheckpoint(std::span<const std::uint8_t> payload, GameCheckpoint& output);

// Host-owned tick coordinator. Call SubmitInput only after the relay envelope
// sender has been authenticated and mapped to its assigned player slot.
// Inputs are immutable once accepted; duplicate, stale and excessively-future
// frames are rejected. AdvanceTick is the only operation that advances time.
class HostTickCoordinator {
public:
    static constexpr std::uint32_t MaxFutureInputTicks = 120;
    static constexpr std::size_t InputHistorySize = 256;

    explicit HostTickCoordinator(std::uint32_t initialTick = 0);

    std::uint32_t CurrentTick() const;
    bool SubmitInput(std::uint8_t authenticatedPlayerIndex, const PlayerInputMessage& input);
    std::array<std::optional<PlayerInputMessage>, MaxNetworkPlayers> AdvanceTick();

private:
    struct InputSlot {
        PlayerInputMessage input{};
        bool occupied = false;
    };

    std::uint32_t mCurrentTick = 0;
    std::array<std::array<InputSlot, InputHistorySize>, MaxNetworkPlayers> mInputs{};
};

} // namespace PaperBoat::Online
