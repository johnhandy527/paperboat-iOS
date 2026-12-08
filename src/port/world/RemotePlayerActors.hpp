#pragma once

#include "port/characters/CharacterController.hpp"
#include "port/online/CoopProtocol.hpp"

#include <array>
#include <cstdint>

namespace PaperBoat::World {

// A network-owned player slot is deliberately separate from gPlayerStatus.
// The engine's map/collision/action code remains authoritative for world
// transforms; this bridge transports intent and character identity into it.
struct RemotePlayerActor {
    bool active = false;
    Characters::CharacterId character = Characters::CharacterId::Mario;
    static constexpr std::size_t InputHistorySize = 32;
    std::array<Online::PlayerInputMessage, InputHistorySize> inputHistory{};
    std::uint32_t inputTick = 0;
    bool hasInput = false;
    std::uint32_t selectionTick = 0;
};

void ResetRemotePlayerActors();
bool ApplyRemoteCharacterSelection(const Online::CharacterSelectionMessage& selection);
bool ApplyRemotePlayerInput(const Online::PlayerInputMessage& input);
bool GetRemotePlayerActor(std::uint8_t playerIndex, RemotePlayerActor& output);
bool ConsumeRemotePlayerInput(std::uint8_t playerIndex, std::uint32_t tick, Online::PlayerInputMessage& output);

} // namespace PaperBoat::World

extern "C" {
void PaperBoat_ResetRemotePlayerActors(void);
int PaperBoat_ApplyRemoteCharacterSelection(std::uint8_t playerIndex, std::uint8_t characterId, std::uint32_t effectiveTick);
int PaperBoat_ApplyRemotePlayerInput(std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX,
                                     std::int8_t stickY, std::uint32_t tick);
int PaperBoat_GetRemotePlayerCharacter(std::uint8_t playerIndex, std::uint8_t* characterId);
int PaperBoat_ConsumeRemotePlayerInput(std::uint8_t playerIndex, std::uint32_t tick,
                                       std::uint16_t* buttons, std::int8_t* stickX, std::int8_t* stickY);
}
