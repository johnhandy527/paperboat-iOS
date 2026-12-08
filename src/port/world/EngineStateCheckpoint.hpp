#pragma once

#include "port/online/HostTickCoordinator.hpp"

namespace PaperBoat::Online {

// Captures a canonical, pointer-free snapshot of the live engine's current
// gameplay state. The snapshot schema intentionally lists fields; it never
// serializes native structs, padding, pointers, or platform-dependent layouts.
bool CaptureEngineStateCheckpoint(std::uint32_t simulationTick, GameCheckpoint& checkpoint);
bool ValidateEngineStateCheckpoint(const GameCheckpoint& checkpoint);

} // namespace PaperBoat::Online
