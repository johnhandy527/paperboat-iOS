#include "HostTickRuntime.h"

#include "common.h"
#include "port/online/HostTickCoordinator.hpp"
#include "port/online/RoomClient.hpp"
#include "port/world/EngineStateCheckpoint.hpp"
#include "port/world/RemotePlayerActors.h"

#include <memory>
#include <mutex>
#include <optional>

namespace {
std::unique_ptr<PaperBoat::Online::HostTickCoordinator> gHostCoordinator;
std::mutex gPendingMutex;
std::array<std::optional<PaperBoat::Online::PlayerInputMessage>, PaperBoat::Online::MaxNetworkPlayers>
    gPendingInputs {};
std::array<std::optional<PaperBoat::Online::PlayerInputMessage>, PaperBoat::Online::MaxNetworkPlayers>
    gLastRemoteInputs {};
}

extern "C" void
PaperBoat_QueueHostInput(std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY) {
    using namespace PaperBoat::Online;
    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host" || playerIndex >= MaxNetworkPlayers
        || playerIndex == room.playerIndex)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(gPendingMutex);
    // Keep the newest complete controller sample; the host assigns its tick
    // at the next simulation boundary instead of trusting the guest clock.
    gPendingInputs[playerIndex] = PlayerInputMessage { playerIndex, buttons, stickX, stickY, 0 };
}

extern "C" void
PaperBoat_AdvanceHostTick(std::uint32_t tick, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY) {
    using namespace PaperBoat::Online;
    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host" || room.playerIndex >= MaxNetworkPlayers) {
        gHostCoordinator.reset();
        std::lock_guard<std::mutex> lock(gPendingMutex);
        for (auto& input : gPendingInputs)
            input.reset();
        for (auto& input : gLastRemoteInputs)
            input.reset();
        return;
    }

    // The engine simulation tick is the clock. Reinitialize only when a room
    // is first connected or the engine has explicitly reset its timeline.
    if (!gHostCoordinator || gHostCoordinator->CurrentTick() + 1 != tick) {
        gHostCoordinator = std::make_unique<HostTickCoordinator>(tick - 1);
    }

    const PlayerInputMessage localInput { static_cast<std::uint8_t>(room.playerIndex), buttons, stickX, stickY, tick };
    if (!gHostCoordinator->SubmitInput(static_cast<std::uint8_t>(room.playerIndex), localInput)) {
        gHostCoordinator.reset();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(gPendingMutex);
        for (std::size_t player = 0; player < gPendingInputs.size(); ++player) {
            if (gPendingInputs[player].has_value()) {
                gLastRemoteInputs[player] = gPendingInputs[player];
                gPendingInputs[player].reset();
            }
            if (!gLastRemoteInputs[player].has_value())
                continue;
            PlayerInputMessage remote = *gLastRemoteInputs[player];
            remote.tick = tick;
            if (gHostCoordinator->SubmitInput(static_cast<std::uint8_t>(player), remote)) {
                // Repeat the latest complete controller sample until a newer
                // one arrives, then stamp and publish it on the host timeline.
                PaperBoat_ApplyRemotePlayerInput(
                    remote.playerIndex, remote.buttons, remote.stickX, remote.stickY, remote.tick
                );
                SendAuthoritativePlayerInput(
                    remote.playerIndex, remote.buttons, remote.stickX, remote.stickY, remote.tick
                );
            }
        }
    }

    const auto scheduled = gHostCoordinator->AdvanceTick();
    if (!scheduled[room.playerIndex].has_value() || scheduled[room.playerIndex]->tick != PaperBoat_GetSimulationTick())
    {
        gHostCoordinator.reset();
    }
}

extern "C" void PaperBoat_PublishHostCheckpoint(std::uint32_t tick) {
    using namespace PaperBoat::Online;
    if ((tick % 120) != 0) {
        return;
    }

    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host") {
        return;
    }

    GameCheckpoint checkpoint;
    if (CaptureEngineStateCheckpoint(tick, checkpoint)) {
        SendGameCheckpoint(checkpoint);
    }
}
