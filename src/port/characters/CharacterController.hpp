#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace PaperBoat::Characters {

inline constexpr std::size_t MaxPlayers = 4;
inline constexpr std::uint32_t SimulationHz = 60;

enum class CharacterId : std::uint8_t {
    Mario = 0,
    Peach,
    ShyGuy,
    Daisy,
    Wario,
    Waluigi,
    Yoshi,
    Birdo,
    Pauline,
    Luigi,
    Bowser,
    Count
};

enum class AbilityId : std::uint8_t {
    None = 0,
    Fireball,
    HeartBloom,
    ItemSwipe,
    FlowerBurst,
    ShoulderCharge,
    Feint,
    FlutterJump,
    EggShot,
    SoundWave,
    GreenMissile,
    FireBreath
};

enum InputButton : std::uint16_t {
    InputNone = 0,
    InputLeft = 1 << 0,
    InputRight = 1 << 1,
    InputJump = 1 << 2,
    InputAbility = 1 << 3,
    InputRun = 1 << 4,
};

struct CharacterDefinition {
    CharacterId id;
    const char* name;
    AbilityId ability;
    float moveSpeed;
    float acceleration;
    float jumpVelocity;
    float abilityCooldownSeconds;
};

const CharacterDefinition* GetCharacterDefinition(CharacterId id);
const std::array<CharacterDefinition, static_cast<std::size_t>(CharacterId::Count)>& GetCharacterRoster();

struct PlayerInput {
    std::uint16_t buttons = InputNone;
};

struct PlayerState {
    CharacterId character = CharacterId::Mario;
    float positionX = 0.0f;
    float positionY = 0.0f;
    float velocityX = 0.0f;
    float velocityY = 0.0f;
    float facing = 1.0f;
    float abilityCooldown = 0.0f;
    std::uint32_t tick = 0;
    bool grounded = true;
    bool abilityActive = false;
};

class CharacterSelection {
public:
    bool Select(std::size_t playerIndex, CharacterId character);
    CharacterId Get(std::size_t playerIndex) const;
    bool IsValidPlayer(std::size_t playerIndex) const;

private:
    std::array<CharacterId, MaxPlayers> selections_ {
        CharacterId::Mario, CharacterId::Peach, CharacterId::ShyGuy, CharacterId::Yoshi
    };
};

class PlayerController {
public:
    explicit PlayerController(CharacterId character = CharacterId::Mario);

    bool SetCharacter(CharacterId character);
    void SetState(const PlayerState& state);
    const PlayerState& GetState() const;
    void Tick(const PlayerInput& input, float deltaSeconds);
    bool CanUseAbility() const;
    AbilityId GetAbility() const;

private:
    PlayerState state_;
};

} // namespace PaperBoat::Characters
