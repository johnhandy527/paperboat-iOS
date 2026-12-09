#include "RemotePlayerActors.hpp"
#include "../online/RoomClient.hpp"

#include <atomic>
#include <mutex>

namespace PaperBoat::World {
namespace {
    std::mutex gActorMutex;
    std::array<RemotePlayerActor, Online::MaxNetworkPlayers> gRemoteActors {};
    std::atomic<std::uint8_t> gLocalCharacterId { static_cast<std::uint8_t>(Characters::CharacterId::Mario) };
    std::atomic<std::uint8_t> gLastPublishedLocalCharacterId { 0xFF };
    std::atomic<bool> gLuigiSpringJumpPending { false };
}

void ResetRemotePlayerActors() {
    std::lock_guard<std::mutex> lock(gActorMutex);
    gRemoteActors = {};
}

bool ApplyRemoteCharacterSelection(const Online::CharacterSelectionMessage& selection) {
    if (selection.playerIndex >= gRemoteActors.size()
        || selection.characterId >= static_cast<std::uint8_t>(Characters::CharacterId::Count))
        return false;
    std::lock_guard<std::mutex> lock(gActorMutex);
    auto& actor = gRemoteActors[selection.playerIndex];
    if (actor.active && selection.effectiveTick < actor.selectionTick)
        return false;
    actor.active = true;
    actor.character = static_cast<Characters::CharacterId>(selection.characterId);
    actor.selectionTick = selection.effectiveTick;
    return true;
}

bool ApplyRemotePlayerInput(const Online::PlayerInputMessage& input) {
    if (input.playerIndex >= gRemoteActors.size())
        return false;
    std::lock_guard<std::mutex> lock(gActorMutex);
    auto& actor = gRemoteActors[input.playerIndex];
    if (!actor.active || (actor.hasInput && input.tick <= actor.inputTick))
        return false;
    actor.inputHistory[input.tick % RemotePlayerActor::InputHistorySize] = input;
    actor.inputTick = input.tick;
    actor.hasInput = true;
    return true;
}

bool GetRemotePlayerActor(std::uint8_t playerIndex, RemotePlayerActor& output) {
    if (playerIndex >= gRemoteActors.size())
        return false;
    std::lock_guard<std::mutex> lock(gActorMutex);
    output = gRemoteActors[playerIndex];
    return output.active;
}

bool ConsumeRemotePlayerInput(std::uint8_t playerIndex, std::uint32_t tick, Online::PlayerInputMessage& output) {
    if (playerIndex >= gRemoteActors.size())
        return false;
    std::lock_guard<std::mutex> lock(gActorMutex);
    const auto& actor = gRemoteActors[playerIndex];
    if (!actor.active || !actor.hasInput)
        return false;
    const auto& frame = actor.inputHistory[tick % RemotePlayerActor::InputHistorySize];
    if (frame.tick != tick)
        return false;
    output = frame;
    return true;
}
} // namespace PaperBoat::World

extern "C" {
void PaperBoat_ResetRemotePlayerActors(void) {
    PaperBoat::World::ResetRemotePlayerActors();
}
int PaperBoat_SetLocalCharacterId(std::uint8_t characterId) {
    if (characterId >= static_cast<std::uint8_t>(PaperBoat::Characters::CharacterId::Count))
        return 0;
    PaperBoat::World::gLocalCharacterId.store(characterId);
    PaperBoat::World::gLuigiSpringJumpPending.store(false);
    // A new room or explicit reselection must be announced even when the
    // selected character has not changed since the previous session.
    PaperBoat::World::gLastPublishedLocalCharacterId.store(0xFF);
    return 1;
}
std::uint8_t PaperBoat_GetLocalCharacterId(void) {
    return PaperBoat::World::gLocalCharacterId.load();
}
void PaperBoat_QueueLuigiSpringJump(void) {
    if (PaperBoat::World::gLocalCharacterId.load() == static_cast<std::uint8_t>(PaperBoat::Characters::CharacterId::Luigi)) {
        PaperBoat::World::gLuigiSpringJumpPending.store(true);
    }
}
int PaperBoat_ConsumeLuigiSpringJump(void) {
    return PaperBoat::World::gLuigiSpringJumpPending.exchange(false) ? 1 : 0;
}
int PaperBoat_ApplyRemoteCharacterSelection(std::uint8_t slot, std::uint8_t character, std::uint32_t tick) {
    return PaperBoat::World::ApplyRemoteCharacterSelection({ slot, character, tick }) ? 1 : 0;
}
int PaperBoat_ApplyRemotePlayerInput(
    std::uint8_t slot, std::uint16_t buttons, std::int8_t x, std::int8_t y, std::uint32_t tick
) {
    return PaperBoat::World::ApplyRemotePlayerInput({ slot, buttons, x, y, tick }) ? 1 : 0;
}
int PaperBoat_GetRemotePlayerCharacter(std::uint8_t slot, std::uint8_t* character) {
    if (character == nullptr)
        return 0;
    PaperBoat::World::RemotePlayerActor actor;
    if (!PaperBoat::World::GetRemotePlayerActor(slot, actor))
        return 0;
    *character = static_cast<std::uint8_t>(actor.character);
    return 1;
}
int PaperBoat_ConsumeRemotePlayerInput(
    std::uint8_t slot, std::uint32_t tick, std::uint16_t* buttons, std::int8_t* x, std::int8_t* y
) {
    if (buttons == nullptr || x == nullptr || y == nullptr)
        return 0;
    PaperBoat::Online::PlayerInputMessage input;
    if (!PaperBoat::World::ConsumeRemotePlayerInput(slot, tick, input))
        return 0;
    *buttons = input.buttons;
    *x = input.stickX;
    *y = input.stickY;
    return 1;
}
void PaperBoat_SendLocalPlayerInput(std::uint32_t tick, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY) {
    const auto room = PaperBoat::Online::GetRoomSnapshot();
    if (room.status != PaperBoat::Online::RoomStatus::Connected)
        return;
    const auto characterId = PaperBoat::World::gLocalCharacterId.load();
    if (PaperBoat::World::gLastPublishedLocalCharacterId.load() != characterId
        && PaperBoat::Online::SendCharacterSelection(characterId, tick)) {
        PaperBoat::World::gLastPublishedLocalCharacterId.store(characterId);
    }
    PaperBoat::Online::SendPlayerInput(buttons, stickX, stickY, tick);
}
}
