#include "HostTickRuntime.h"

#include "common.h"
#include "port/online/HostTickCoordinator.hpp"
#include "port/online/RoomClient.hpp"
#include "port/world/EngineStateCheckpoint.hpp"
#include "port/world/RemotePlayerActors.h"

#include <array>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>

namespace {
using namespace PaperBoat::Online;

std::unique_ptr<HostTickCoordinator> gHostCoordinator;
std::mutex gPendingMutex;
std::array<std::optional<PlayerInputMessage>, MaxNetworkPlayers> gPendingInputs {};
std::array<std::optional<PlayerInputMessage>, MaxNetworkPlayers> gLastRemoteInputs {};

void ResetHostTickState() {
    gHostCoordinator.reset();
    std::lock_guard<std::mutex> lock(gPendingMutex);
    for (auto& input : gPendingInputs)
        input.reset();
    for (auto& input : gLastRemoteInputs)
        input.reset();
}
} // namespace

extern "C" void
PaperBoat_QueueHostInput(std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY) {
    using namespace PaperBoat::Online;
    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host" || playerIndex >= MaxNetworkPlayers
        || playerIndex == room.playerIndex || playerIndex != (room.playerIndex == 0 ? 1 : 0))
    {
        return;
    }

    std::lock_guard<std::mutex> lock(gPendingMutex);
    // The relay sender has already been mapped to a player slot. Retain the
    // latest complete sample; the host stamps it at the next engine boundary.
    gPendingInputs[playerIndex] = PlayerInputMessage { playerIndex, buttons, stickX, stickY, 0 };
}

extern "C" void
PaperBoat_AdvanceHostTick(std::uint32_t tick, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY) {
    using namespace PaperBoat::Online;
    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host" || room.playerIndex >= MaxNetworkPlayers
        || tick == 0)
    {
        ResetHostTickState();
        return;
    }

    // The engine's gated simulation counter is authoritative. Never silently
    // skip a tick: reset the coordinator if the engine timeline discontinuity
    // indicates a room transition or simulation reset.
    if (!gHostCoordinator) {
        gHostCoordinator = std::make_unique<HostTickCoordinator>(tick - 1);
    } else if (gHostCoordinator->CurrentTick() != tick - 1) {
        ResetHostTickState();
        gHostCoordinator = std::make_unique<HostTickCoordinator>(tick - 1);
    }

    const auto localPlayer = static_cast<std::uint8_t>(room.playerIndex);
    const PlayerInputMessage localInput { localPlayer, buttons, stickX, stickY, tick };
    if (!gHostCoordinator->SubmitInput(localPlayer, localInput)) {
        ResetHostTickState();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(gPendingMutex);
        for (std::size_t player = 0; player < gPendingInputs.size(); ++player) {
            if (player == room.playerIndex)
                continue;

            if (gPendingInputs[player].has_value()) {
                gLastRemoteInputs[player] = gPendingInputs[player];
                gPendingInputs[player].reset();
            }
            if (!gLastRemoteInputs[player].has_value())
                continue;

            PlayerInputMessage remote = *gLastRemoteInputs[player];
            remote.tick = tick;
            gHostCoordinator->SubmitInput(static_cast<std::uint8_t>(player), remote);
        }
    }

    // Consume the coordinator's output, not the raw network sample. Remote
    // actor history and the authoritative echo therefore share the exact
    // simulation tick that the engine is about to execute.
    const auto scheduled = gHostCoordinator->AdvanceTick();
    if (gHostCoordinator->CurrentTick() != tick || !scheduled[room.playerIndex].has_value()
        || scheduled[room.playerIndex]->tick != tick || PaperBoat_GetSimulationTick() != tick)
    {
        ResetHostTickState();
        return;
    }

    for (std::size_t player = 0; player < scheduled.size(); ++player) {
        if (player == room.playerIndex || !scheduled[player].has_value())
            continue;

        const PlayerInputMessage& authoritative = *scheduled[player];
        PaperBoat_ApplyRemotePlayerInput(
            authoritative.playerIndex, authoritative.buttons, authoritative.stickX, authoritative.stickY,
            authoritative.tick
        );
        SendAuthoritativePlayerInput(
            authoritative.playerIndex, authoritative.buttons, authoritative.stickX, authoritative.stickY,
            authoritative.tick
        );
    }
}

extern "C" void PaperBoat_PublishHostCheckpoint(std::uint32_t tick) {
    using namespace PaperBoat::Online;
    if (tick == 0 || (tick % 120) != 0)
        return;

    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host")
        return;

    GameCheckpoint checkpoint;
    if (!CaptureEngineStateCheckpoint(tick, checkpoint) || checkpoint.simulationTick != tick
        || !ValidateEngineStateCheckpoint(checkpoint))
    {
        return;
    }

    SendGameCheckpoint(checkpoint);
}
