#include "CharacterController.hpp"

#include <algorithm>
#include <cmath>

namespace PaperBoat::Characters {
namespace {
    constexpr float Gravity = 24.0f;
    constexpr float GroundFriction = 18.0f;
    constexpr float AbilityDuration = 0.18f;
    constexpr float MaxDeltaSeconds = 1.0f / 15.0f;
    constexpr std::uint16_t Has(std::uint16_t buttons, InputButton button) {
        return buttons & static_cast<std::uint16_t>(button);
    }
}

const std::array<CharacterDefinition, static_cast<std::size_t>(CharacterId::Count)> Roster { {
    { CharacterId::Mario, "Mario", AbilityId::Fireball, 5.0f, 24.0f, 9.0f, 1.00f },
    { CharacterId::Peach, "Peach", AbilityId::HeartBloom, 4.7f, 22.0f, 9.4f, 1.40f },
    { CharacterId::ShyGuy, "Shy Guy", AbilityId::ItemSwipe, 5.4f, 29.0f, 8.8f, 1.20f },
    { CharacterId::Daisy, "Daisy", AbilityId::FlowerBurst, 5.2f, 27.0f, 9.2f, 1.35f },
    { CharacterId::Wario, "Wario", AbilityId::ShoulderCharge, 4.2f, 18.0f, 8.2f, 1.60f },
    { CharacterId::Waluigi, "Waluigi", AbilityId::Feint, 5.1f, 25.0f, 9.8f, 1.30f },
    { CharacterId::Yoshi, "Yoshi", AbilityId::FlutterJump, 5.8f, 31.0f, 10.0f, 1.10f },
    { CharacterId::Birdo, "Birdo", AbilityId::EggShot, 4.8f, 23.0f, 8.9f, 1.25f },
    { CharacterId::Pauline, "Pauline", AbilityId::SoundWave, 5.0f, 24.0f, 9.1f, 1.45f },
    { CharacterId::Luigi, "Luigi", AbilityId::GreenMissile, 4.9f, 22.0f, 10.4f, 1.25f },
    { CharacterId::Bowser, "Bowser", AbilityId::FireBreath, 3.9f, 17.0f, 8.0f, 1.75f },
} };

const CharacterDefinition* GetCharacterDefinition(CharacterId id) {
    const auto index = static_cast<std::size_t>(id);
    return index < Roster.size() ? &Roster[index] : nullptr;
}

const std::array<CharacterDefinition, static_cast<std::size_t>(CharacterId::Count)>& GetCharacterRoster() {
    return Roster;
}

bool CharacterSelection::Select(std::size_t playerIndex, CharacterId character) {
    if (!IsValidPlayer(playerIndex) || GetCharacterDefinition(character) == nullptr) {
        return false;
    }
    selections_[playerIndex] = character;
    return true;
}

CharacterId CharacterSelection::Get(std::size_t playerIndex) const {
    return IsValidPlayer(playerIndex) ? selections_[playerIndex] : CharacterId::Mario;
}

bool CharacterSelection::IsValidPlayer(std::size_t playerIndex) const {
    return playerIndex < selections_.size();
}

PlayerController::PlayerController(CharacterId character) {
    SetCharacter(character);
}

bool PlayerController::SetCharacter(CharacterId character) {
    if (GetCharacterDefinition(character) == nullptr) {
        return false;
    }
    state_ = {};
    state_.character = character;
    state_.grounded = true;
    state_.facing = 1.0f;
    return true;
}

void PlayerController::SetState(const PlayerState& state) {
    if (GetCharacterDefinition(state.character) != nullptr) {
        state_ = state;
    }
}

const PlayerState& PlayerController::GetState() const {
    return state_;
}

AbilityId PlayerController::GetAbility() const {
    const auto* definition = GetCharacterDefinition(state_.character);
    return definition == nullptr ? AbilityId::None : definition->ability;
}

bool PlayerController::CanUseAbility() const {
    return state_.abilityCooldown <= 0.0f;
}

void PlayerController::Tick(const PlayerInput& input, float deltaSeconds) {
    const auto* definition = GetCharacterDefinition(state_.character);
    if (definition == nullptr || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) {
        return;
    }

    const float dt = std::min(deltaSeconds, MaxDeltaSeconds);
    const bool left = Has(input.buttons, InputLeft);
    const bool right = Has(input.buttons, InputRight);
    const float direction = left == right ? 0.0f : (right ? 1.0f : -1.0f);
    const float runMultiplier = Has(input.buttons, InputRun) ? 1.25f : 1.0f;
    const float targetSpeed = direction * definition->moveSpeed * runMultiplier;
    const float acceleration = direction == 0.0f ? GroundFriction : definition->acceleration;
    const float speedDelta = acceleration * dt;

    if (state_.velocityX < targetSpeed) {
        state_.velocityX = std::min(targetSpeed, state_.velocityX + speedDelta);
    } else if (state_.velocityX > targetSpeed) {
        state_.velocityX = std::max(targetSpeed, state_.velocityX - speedDelta);
    }
    if (direction != 0.0f) {
        state_.facing = direction;
    }

    if (Has(input.buttons, InputJump) && state_.grounded) {
        state_.velocityY = definition->jumpVelocity;
        state_.grounded = false;
    }

    state_.abilityActive = false;
    if (Has(input.buttons, InputAbility) && CanUseAbility()) {
        state_.abilityCooldown = definition->abilityCooldownSeconds;
        state_.abilityActive = true;
        if (state_.character == CharacterId::Waluigi) {
            state_.velocityX = -state_.facing * definition->moveSpeed * 0.65f;
        } else if (state_.character == CharacterId::Wario) {
            state_.velocityX = state_.facing * definition->moveSpeed * 1.8f;
        } else if (state_.character == CharacterId::Yoshi && !state_.grounded) {
            state_.velocityY = std::max(state_.velocityY, definition->jumpVelocity * 0.72f);
        } else if (state_.character == CharacterId::ShyGuy || state_.character == CharacterId::Daisy) {
            state_.velocityX = state_.facing * definition->moveSpeed * 1.35f;
        } else if (state_.character == CharacterId::Luigi) {
            state_.velocityY = std::max(state_.velocityY, definition->jumpVelocity * 1.45f);
            state_.grounded = false;
        } else if (state_.character == CharacterId::Bowser) {
            state_.velocityX = state_.facing * definition->moveSpeed * 1.7f;
        }
    }

    if (!state_.grounded) {
        state_.velocityY -= Gravity * dt;
        state_.positionY += state_.velocityY * dt;
        if (state_.positionY <= 0.0f) {
            state_.positionY = 0.0f;
            state_.velocityY = 0.0f;
            state_.grounded = true;
        }
    }

    state_.positionX += state_.velocityX * dt;
    state_.abilityCooldown = std::max(0.0f, state_.abilityCooldown - dt);
    ++state_.tick;
}

} // namespace PaperBoat::Characters
