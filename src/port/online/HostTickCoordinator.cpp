#include "HostTickCoordinator.hpp"

#include <algorithm>
#include <limits>

namespace PaperBoat::Online {
namespace {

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
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[offset]) << 8)
        | static_cast<std::uint16_t>(data[offset + 1]));
}

std::uint32_t ReadU32(std::span<const std::uint8_t> data, std::size_t offset) {
    return (static_cast<std::uint32_t>(data[offset]) << 24)
        | (static_cast<std::uint32_t>(data[offset + 1]) << 16)
        | (static_cast<std::uint32_t>(data[offset + 2]) << 8)
        | static_cast<std::uint32_t>(data[offset + 3]);
}

std::uint64_t ReadU64(std::span<const std::uint8_t> data, std::size_t offset) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        value = (value << 8) | data[offset + i];
    }
    return value;
}

bool HasDigest(const std::array<std::uint8_t, StateHashBytes>& digest) {
    return std::any_of(digest.begin(), digest.end(), [](std::uint8_t byte) { return byte != 0; });
}

} // namespace

bool EncodeGameCheckpoint(const GameCheckpoint& checkpoint, std::vector<std::uint8_t>& output) {
    output.clear();
    if (checkpoint.schemaVersion != CheckpointSchemaVersion
        || checkpoint.stateBytes.size() > MaxCheckpointStateBytes
        || checkpoint.stateBytes.size() > std::numeric_limits<std::uint32_t>::max()
        || !HasDigest(checkpoint.stateHash))
    {
        return false;
    }

    output.reserve(CheckpointHeaderBytes + checkpoint.stateBytes.size());
    WriteU16(output, checkpoint.schemaVersion);
    WriteU16(output, 0); // Reserved flags; must remain zero in schema v1.
    WriteU64(output, checkpoint.simulationTick);
    WriteU32(output, checkpoint.sceneId);
    output.insert(output.end(), checkpoint.stateHash.begin(), checkpoint.stateHash.end());
    WriteU32(output, static_cast<std::uint32_t>(checkpoint.stateBytes.size()));
    output.insert(output.end(), checkpoint.stateBytes.begin(), checkpoint.stateBytes.end());
    return output.size() <= MaxPayloadBytes;
}

bool DecodeGameCheckpoint(std::span<const std::uint8_t> payload, GameCheckpoint& output) {
    if (payload.size() < CheckpointHeaderBytes || payload.size() > MaxPayloadBytes
        || ReadU16(payload, 0) != CheckpointSchemaVersion || ReadU16(payload, 2) != 0)
    {
        return false;
    }

    const std::uint32_t stateBytes = ReadU32(payload, 48);
    if (stateBytes > MaxCheckpointStateBytes
        || payload.size() != CheckpointHeaderBytes + static_cast<std::size_t>(stateBytes))
    {
        return false;
    }

    GameCheckpoint decoded;
    decoded.schemaVersion = CheckpointSchemaVersion;
    decoded.simulationTick = ReadU64(payload, 4);
    decoded.sceneId = ReadU32(payload, 12);
    std::copy_n(payload.begin() + 16, StateHashBytes, decoded.stateHash.begin());
    if (!HasDigest(decoded.stateHash)) {
        return false;
    }
    decoded.stateBytes.assign(payload.begin() + CheckpointHeaderBytes, payload.end());
    output = std::move(decoded);
    return true;
}

HostTickCoordinator::HostTickCoordinator(std::uint64_t initialTick) : mCurrentTick(initialTick) {
}

std::uint64_t HostTickCoordinator::CurrentTick() const {
    return mCurrentTick;
}

bool HostTickCoordinator::SubmitInput(std::uint8_t authenticatedPlayerIndex, const PlayerInputMessage& input) {
    if (authenticatedPlayerIndex >= MaxNetworkPlayers || input.playerIndex != authenticatedPlayerIndex
        || input.tick <= mCurrentTick || input.tick - mCurrentTick > MaxFutureInputTicks)
    {
        return false;
    }

    auto& slot = mInputs[authenticatedPlayerIndex][input.tick % InputHistorySize];
    if (slot.occupied && slot.input.tick == input.tick) {
        return false;
    }
    slot.input = input;
    slot.occupied = true;
    return true;
}

std::array<std::optional<PlayerInputMessage>, MaxNetworkPlayers> HostTickCoordinator::AdvanceTick() {
    std::array<std::optional<PlayerInputMessage>, MaxNetworkPlayers> inputs{};
    if (mCurrentTick == std::numeric_limits<std::uint64_t>::max()) {
        return inputs;
    }

    ++mCurrentTick;
    for (std::size_t player = 0; player < MaxNetworkPlayers; ++player) {
        auto& slot = mInputs[player][mCurrentTick % InputHistorySize];
        if (slot.occupied && slot.input.tick == mCurrentTick) {
            inputs[player] = slot.input;
            slot.occupied = false;
        }
    }
    return inputs;
}

} // namespace PaperBoat::Online
