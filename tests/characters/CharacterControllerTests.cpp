#include "CharacterController.hpp"

#include <cmath>
#include <iostream>

using namespace PaperBoat::Characters;

namespace {
bool Check(bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}
}

int main() {
    bool ok = true;
    const auto& roster = GetCharacterRoster();
    ok &= Check(roster.size() == 11, "roster includes Mario, Peach and nine additions");

    CharacterSelection selection;
    ok &= Check(selection.Select(0, CharacterId::ShyGuy), "valid player can select Shy Guy");
    ok &= Check(selection.Get(0) == CharacterId::ShyGuy, "selection persists");
    ok &= Check(!selection.Select(MaxPlayers, CharacterId::Daisy), "out-of-range player is rejected");
    ok &= Check(!selection.Select(1, static_cast<CharacterId>(255)), "invalid character is rejected");

    PlayerController yoshi(CharacterId::Yoshi);
    ok &= Check(yoshi.GetAbility() == AbilityId::FlutterJump, "Yoshi has flutter jump ability");
    yoshi.Tick({static_cast<std::uint16_t>(InputRight | InputJump)}, 1.0f / SimulationHz);
    ok &= Check(yoshi.GetState().positionX > 0.0f, "right input advances player");
    ok &= Check(!yoshi.GetState().grounded, "jump leaves ground");
    const float beforeFlutter = yoshi.GetState().velocityY;
    yoshi.Tick({static_cast<std::uint16_t>(InputAbility)}, 1.0f / SimulationHz);
    ok &= Check(yoshi.GetState().velocityY >= beforeFlutter, "Yoshi flutter ability sustains upward motion");

    PlayerController wario(CharacterId::Wario);
    wario.Tick({static_cast<std::uint16_t>(InputRight | InputAbility)}, 1.0f / SimulationHz);
    ok &= Check(wario.GetState().velocityX > 0.0f, "Wario charge propels forward");
    ok &= Check(!wario.CanUseAbility(), "ability cooldown is applied");

    const auto tickBeforeInvalid = wario.GetState().tick;
    wario.Tick({static_cast<std::uint16_t>(InputRight)}, -1.0f);
    ok &= Check(wario.GetState().tick == tickBeforeInvalid, "invalid delta time is ignored");

    PlayerController birdo(CharacterId::Birdo);
    ok &= Check(birdo.GetAbility() == AbilityId::EggShot, "Birdo receives egg shot ability");

    PlayerController luigi(CharacterId::Luigi);
    ok &= Check(luigi.GetAbility() == AbilityId::GreenMissile, "Luigi receives Green Missile ability");
    luigi.Tick({static_cast<std::uint16_t>(InputAbility)}, 1.0f / SimulationHz);
    ok &= Check(!luigi.GetState().grounded && luigi.GetState().velocityY > 0.0f,
                "Luigi ability launches him into a high jump");

    PlayerController bowser(CharacterId::Bowser);
    ok &= Check(bowser.GetAbility() == AbilityId::FireBreath, "Bowser receives Fire Breath ability");
    bowser.Tick({static_cast<std::uint16_t>(InputRight | InputAbility)}, 1.0f / SimulationHz);
    ok &= Check(bowser.GetState().velocityX > 0.0f, "Bowser ability charges forward");

    return ok ? 0 : 1;
}
