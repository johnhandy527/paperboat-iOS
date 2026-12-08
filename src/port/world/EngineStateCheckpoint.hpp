#pragma once

#include "port/online/HostTickCoordinator.hpp"

namespace PaperBoat::Online {

// Captures a canonical, pointer-free snapshot of the live engine's player and
// session core: map identity, game mode/RNG/input, Mario movement/action state,
// player progression/inventory, and scheduled remote-player slots. NPCs, entities, map flags, event scripts,
// battle actors, and camera/renderer state are intentionally not claimed as
// covered yet. Fields are listed explicitly; native structs/pointers/padding
// are never serialized.
bool CaptureEngineStateCheckpoint(std::uint32_t simulationTick, GameCheckpoint& checkpoint);
bool ValidateEngineStateCheckpoint(const GameCheckpoint& checkpoint);

} // namespace PaperBoat::Online
