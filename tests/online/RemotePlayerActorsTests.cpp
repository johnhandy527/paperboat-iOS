#include "port/world/RemotePlayerActors.hpp"
#include "port/characters/PlayableCharacterEngine.h"

#include <cstdint>
#include <iostream>

int main() {
    using namespace PaperBoat;
    World::ResetRemotePlayerActors();

    if (!PaperBoat_SetLocalCharacterId(static_cast<std::uint8_t>(Characters::CharacterId::Luigi))
        || PaperBoat_GetLocalCharacterId() != static_cast<std::uint8_t>(Characters::CharacterId::Luigi)) {
        std::cerr << "local playable-character selection was not retained\n";
        return 1;
    }
    if (!PaperBoat_ShouldTriggerLuigiSpringJump(PAPERBOAT_CHARACTER_LUIGI, PAPERBOAT_LUIGI_SPRING_JUMP_BUTTON_MASK)
        || PaperBoat_ShouldTriggerLuigiSpringJump(PAPERBOAT_CHARACTER_MARIO, PAPERBOAT_LUIGI_SPRING_JUMP_BUTTON_MASK)
        || PaperBoat_ShouldTriggerLuigiSpringJump(PAPERBOAT_CHARACTER_LUIGI, 0)
        || PaperBoat_ShouldTriggerLuigiSpringJump(PAPERBOAT_CHARACTER_LUIGI, 0x00000008u)) {
        std::cerr << "Luigi spring-jump input gating is incorrect\n";
        return 1;
    }
    PaperBoat_QueueLuigiSpringJump();
    if (!PaperBoat_ConsumeLuigiSpringJump() || PaperBoat_ConsumeLuigiSpringJump()) {
        std::cerr << "Luigi spring-jump request was not consumed exactly once\n";
        return 1;
    }
    PaperBoat_SetLocalCharacterId(PAPERBOAT_CHARACTER_MARIO);
    PaperBoat_QueueLuigiSpringJump();
    if (PaperBoat_ConsumeLuigiSpringJump()) {
        std::cerr << "non-Luigi character queued a spring jump\n";
        return 1;
    }
    PaperBoat_SetLocalCharacterId(PAPERBOAT_CHARACTER_LUIGI);
    if (PaperBoat_SetLocalCharacterId(0xFF)
        || PaperBoat_GetLocalCharacterId() != static_cast<std::uint8_t>(Characters::CharacterId::Luigi)) {
        std::cerr << "invalid local character selection was accepted\n";
        return 1;
    }
    if (!PaperBoat_SetLocalCharacterId(static_cast<std::uint8_t>(Characters::CharacterId::Mario))) {
        std::cerr << "could not restore default local character\n";
        return 1;
    }

    if (!World::ApplyRemoteCharacterSelection({1, static_cast<std::uint8_t>(Characters::CharacterId::Yoshi), 10})) {
        std::cerr << "remote character selection rejected\n";
        return 1;
    }
    World::RemotePlayerActor actor;
    if (!World::GetRemotePlayerActor(1, actor) || actor.character != Characters::CharacterId::Yoshi) {
        std::cerr << "remote actor selection not retained\n";
        return 1;
    }
    if (World::ApplyRemoteCharacterSelection({1, 99, 11})
        || World::ApplyRemoteCharacterSelection({4, 1, 11})
        || World::ApplyRemoteCharacterSelection({1, 2, 9})) {
        std::cerr << "invalid or stale selection accepted\n";
        return 1;
    }
    if (!World::ApplyRemotePlayerInput({1, 0x001f, -64, 80, 12})) {
        std::cerr << "remote input rejected\n";
        return 1;
    }
    Online::PlayerInputMessage input;
    if (!World::ConsumeRemotePlayerInput(1, 12, input) || input.buttons != 0x001f
        || input.stickX != -64 || input.stickY != 80) {
        std::cerr << "tick-matched remote input not consumable\n";
        return 1;
    }
    if (World::ApplyRemotePlayerInput({1, 0, 0, 0, 11})
        || World::ConsumeRemotePlayerInput(1, 11, input)) {
        std::cerr << "stale remote input accepted\n";
        return 1;
    }
    World::ResetRemotePlayerActors();
    if (World::GetRemotePlayerActor(1, actor)) {
        std::cerr << "remote actor registry did not reset\n";
        return 1;
    }
    return 0;
}
