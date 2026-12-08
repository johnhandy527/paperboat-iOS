#include "HostTickRuntime.h"

#include "common.h"
#include "port/online/HostTickCoordinator.hpp"
#include "port/online/RoomClient.hpp"
#include "port/world/EngineStateCheckpoint.hpp"
#include "port/world/RemotePlayerActors.h"

#include <memory>

namespace {
std::unique_ptr<PaperBoat::Online::HostTickCoordinator> gHostCoordinator;
}

extern "C" void PaperBoat_AdvanceHostTick(
    std::uint32_t tick, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY
) {
    using namespace PaperBoat::Online;
    const RoomSnapshot room = GetRoomSnapshot();
    if (room.status != RoomStatus::Connected || room.role != "host" || room.playerIndex >= MaxNetworkPlayers) {
        gHostCoordinator.reset();
        return;
    }

    // The engine simulation tick is the clock. Reinitialize only when a room
    // is first connected or the engine has explicitly reset its timeline.
    if (!gHostCoordinator || gHostCoordinator->CurrentTick() + 1 != tick) {
        gHostCoordinator = std::make_unique<HostTickCoordinator>(tick - 1);
    }

    const PlayerInputMessage localInput {
        static_cast<std::uint8_t>(room.playerIndex), buttons, stickX, stickY, tick
    };
    if (!gHostCoordinator->SubmitInput(static_cast<std::uint8_t>(room.playerIndex), localInput)) {
        return;
    }

    const auto scheduled = gHostCoordinator->AdvanceTick();
    // The local input was already sampled by update_input() at this exact
    // engine boundary. Requiring its scheduled copy proves the coordinator
    // advanced in lockstep with the real simulation tick.
    if (!scheduled[room.playerIndex].has_value()
        || scheduled[room.playerIndex]->tick != PaperBoat_GetSimulationTick()) {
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
