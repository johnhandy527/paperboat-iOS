#include "EngineStateCheckpoint.hpp"

#include "common.h"
#include "game_modes.h"
#include "port/world/RemotePlayerActors.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace PaperBoat::Online {
namespace {

    class StateWriter {
    public:
        void AppendByte(std::uint8_t value) {
            mBytes.push_back(value);
        }
        void AppendWord(std::uint16_t value) {
            AppendByte(static_cast<std::uint8_t>(value >> 8));
            AppendByte(static_cast<std::uint8_t>(value));
        }
        void AppendDword(std::uint32_t value) {
            AppendByte(static_cast<std::uint8_t>(value >> 24));
            AppendByte(static_cast<std::uint8_t>(value >> 16));
            AppendByte(static_cast<std::uint8_t>(value >> 8));
            AppendByte(static_cast<std::uint8_t>(value));
        }
        void AppendFloat(float value) {
            AppendDword(std::bit_cast<std::uint32_t>(value));
        }
        const std::vector<std::uint8_t>& Data() const {
            return mBytes;
        }

    private:
        std::vector<std::uint8_t> mBytes;
    };

    // Four independently seeded FNV-1a lanes form a deterministic 256-bit
    // divergence checksum. This is not a cryptographic authenticity mechanism.
    std::array<std::uint8_t, StateHashBytes> Digest(const std::vector<std::uint8_t>& bytes) {
        constexpr std::uint64_t Prime = 1099511628211ULL;
        std::array<std::uint64_t, 4> lanes { 14695981039346656037ULL, 7809847782465536322ULL, 9650029242287828579ULL,
                                             2870177450012600261ULL };

        for (std::size_t i = 0; i < bytes.size(); ++i) {
            for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
                lanes[lane] ^= static_cast<std::uint64_t>(bytes[i]) + (i << (lane + 1));
                lanes[lane] *= Prime + (lane * 2);
                lanes[lane] ^= lanes[lane] >> (29 + lane);
            }
        }

        std::array<std::uint8_t, StateHashBytes> result {};
        for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
            for (std::size_t byte = 0; byte < 8; ++byte) {
                result[lane * 8 + byte] = static_cast<std::uint8_t>(lanes[lane] >> (56 - byte * 8));
            }
        }
        return result;
    }

    void WriteVec3(StateWriter& writer, const Vec3f& value) {
        writer.AppendFloat(value.x);
        writer.AppendFloat(value.y);
        writer.AppendFloat(value.z);
    }

    void WritePlayerData(StateWriter& writer) {
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.bootsLevel));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.hammerLevel));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.curHP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.curMaxHP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.hardMaxHP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.curFP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.curMaxFP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.hardMaxFP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.maxBP));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.level));
        writer.AppendByte(gPlayerData.hasActionCommands ? 1 : 0);
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerData.coins));
        writer.AppendByte(gPlayerData.starPieces);
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.starPoints));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.curPartner));
        for (const auto& partner : gPlayerData.partners) {
            writer.AppendByte(partner.enabled);
            writer.AppendByte(static_cast<std::uint8_t>(partner.level));
            for (auto value : partner.unk_02)
                writer.AppendWord(static_cast<std::uint16_t>(value));
        }
        for (auto value : gPlayerData.keyItems)
            writer.AppendWord(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.badges)
            writer.AppendWord(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.invItems)
            writer.AppendWord(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.storedItems)
            writer.AppendWord(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.equippedBadges)
            writer.AppendWord(static_cast<std::uint16_t>(value));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.merleeSpellType));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.merleeCastsLeft));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerData.merleeTurnCount));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.maxStarPower));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerData.starPower));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerData.starBeamLevel));
        writer.AppendWord(gPlayerData.actionCommandAttempts);
        writer.AppendWord(gPlayerData.actionCommandSuccesses);
        writer.AppendWord(gPlayerData.hitsTaken);
        writer.AppendWord(gPlayerData.hitsBlocked);
        writer.AppendWord(gPlayerData.playerFirstStrikes);
        writer.AppendWord(gPlayerData.enemyFirstStrikes);
        writer.AppendWord(gPlayerData.powerBounces);
        writer.AppendWord(gPlayerData.battlesCount);
        writer.AppendWord(gPlayerData.battlesWon);
        writer.AppendWord(gPlayerData.fleeAttempts);
        writer.AppendWord(gPlayerData.battlesFled);
        writer.AppendWord(gPlayerData.trainingsDone);
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerData.walkingStepsTaken));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerData.runningStepsTaken));
        writer.AppendDword(gPlayerData.totalCoinsEarned);
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerData.idleFrameCounter));
        writer.AppendDword(gPlayerData.frameCounter);
        writer.AppendWord(gPlayerData.quizzesAnswered);
        writer.AppendWord(gPlayerData.quizzesCorrect);
        for (auto value : gPlayerData.partnerUnlockedTime)
            writer.AppendDword(static_cast<std::uint32_t>(value));
        for (auto value : gPlayerData.partnerUsedTime)
            writer.AppendDword(static_cast<std::uint32_t>(value));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerData.tradeEventStartTime));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerData.droTreeHintTime));
        writer.AppendWord(gPlayerData.starPiecesCollected);
        writer.AppendWord(gPlayerData.jumpGamePlays);
        writer.AppendDword(gPlayerData.jumpGameTotal);
        writer.AppendWord(gPlayerData.jumpGameRecord);
        writer.AppendWord(gPlayerData.smashGamePlays);
        writer.AppendDword(gPlayerData.smashGameTotal);
        writer.AppendWord(gPlayerData.smashGameRecord);
    }

    std::vector<std::uint8_t> SerializeLiveEngineState() {
        StateWriter writer;
        writer.AppendWord(2); // Engine gameplay snapshot schema.
        writer.AppendDword(static_cast<std::uint32_t>(get_game_mode()));

        // Current world identity and deterministic engine inputs.
        writer.AppendWord(static_cast<std::uint16_t>(gGameStatusPtr->areaID));
        writer.AppendWord(static_cast<std::uint16_t>(gGameStatusPtr->mapID));
        writer.AppendWord(static_cast<std::uint16_t>(gGameStatusPtr->entryID));
        writer.AppendDword(gGameStatusPtr->nextRNG);
        writer.AppendWord(gGameStatusPtr->frameCounter);
        for (std::size_t i = 0; i < 4; ++i) {
            writer.AppendDword(gGameStatusPtr->curButtons[i]);
            writer.AppendDword(gGameStatusPtr->pressedButtons[i]);
            writer.AppendDword(gGameStatusPtr->heldButtons[i]);
            writer.AppendDword(gGameStatusPtr->prevButtons[i]);
            writer.AppendByte(static_cast<std::uint8_t>(gGameStatusPtr->stickX[i]));
            writer.AppendByte(static_cast<std::uint8_t>(gGameStatusPtr->stickY[i]));
        }
        WriteVec3(writer, gGameStatusPtr->playerPos);
        writer.AppendFloat(gGameStatusPtr->playerYaw);

        // Live player simulation: movement, jump integration, action and input state.
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.flags));
        writer.AppendDword(gPlayerStatus.animFlags);
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.curStateTime));
        WriteVec3(writer, gPlayerStatus.pushVel);
        WriteVec3(writer, gPlayerStatus.pos);
        writer.AppendFloat(gPlayerStatus.groundAnglesXZ.x);
        writer.AppendFloat(gPlayerStatus.groundAnglesXZ.y);
        writer.AppendFloat(gPlayerStatus.jumpFromPos.x);
        writer.AppendFloat(gPlayerStatus.jumpFromPos.z);
        writer.AppendFloat(gPlayerStatus.landPos.x);
        writer.AppendFloat(gPlayerStatus.landPos.z);
        writer.AppendFloat(gPlayerStatus.jumpFromHeight);
        writer.AppendFloat(gPlayerStatus.jumpApexHeight);
        writer.AppendFloat(gPlayerStatus.curSpeed);
        writer.AppendFloat(gPlayerStatus.walkSpeed);
        writer.AppendFloat(gPlayerStatus.runSpeed);
        writer.AppendFloat(gPlayerStatus.overlapPushAmount);
        writer.AppendFloat(gPlayerStatus.groundNormalPitch);
        writer.AppendFloat(gPlayerStatus.maxJumpSpeed);
        for (float value : gPlayerStatus.gravityIntegrator)
            writer.AppendFloat(value);
        writer.AppendFloat(gPlayerStatus.targetYaw);
        writer.AppendFloat(gPlayerStatus.curYaw);
        writer.AppendFloat(gPlayerStatus.overlapPushYaw);
        writer.AppendFloat(gPlayerStatus.pitch);
        for (float value : gPlayerStatus.flipYaw)
            writer.AppendFloat(value);
        writer.AppendFloat(gPlayerStatus.heading);
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.trueAnimation));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.colliderHeight));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.colliderDiameter));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.actionState));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.prevActionState));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.actionSubstate));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.anim));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.timeInAir));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.peakJumpTime));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.curButtons));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.pressedButtons));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.heldButtons));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[0]));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[1]));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.inputBufPos));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.poundImpactDelay));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.peachDisguise));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.availableDisguiseType));
        writer.AppendByte(gPlayerStatus.curAlpha);
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.moveFrames));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerStatus.unk_60));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.hazardType));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.peachItemHeld));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerStatus.interactingWithID));
        writer.AppendFloat(gPlayerStatus.spinRate);
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerStatus.camResetDelay));

        // Spin input/physics affects the next movement update.
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerSpinState.stopSoundTimer));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerSpinState.hasBufferedSpin));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerSpinState.hitWallTime));
        writer.AppendByte(static_cast<std::uint8_t>(gPlayerSpinState.spinCountdown));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerSpinState.prevActionState));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.x));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.y));
        writer.AppendFloat(gPlayerSpinState.spinDirectionMagnitude);
        writer.AppendFloat(gPlayerSpinState.spinDirection.x);
        writer.AppendFloat(gPlayerSpinState.spinDirection.y);
        writer.AppendFloat(gPlayerSpinState.inputMagnitude);
        writer.AppendFloat(gPlayerSpinState.spinRate);
        writer.AppendFloat(gPlayerSpinState.speedScale);
        writer.AppendFloat(gPlayerSpinState.frictionScale);
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerSpinState.initialSpinTime));
        writer.AppendWord(static_cast<std::uint16_t>(gPlayerSpinState.fullSpeedSpinTime));
        writer.AppendDword(static_cast<std::uint32_t>(gPlayerSpinState.spinSoundID));

        // Persistent player progression and inventory are part of gameplay state.
        WritePlayerData(writer);

        // The network-controlled partner/remote actors are part of the same
        // host tick. Serialize their identity and most recent scheduled input
        // without copying the native actor structs or ring-buffer padding.
        for (std::uint8_t player = 0; player < MaxNetworkPlayers; ++player) {
            World::RemotePlayerActor actor;
            const bool active = World::GetRemotePlayerActor(player, actor);
            writer.AppendByte(active ? 1 : 0);
            writer.AppendByte(active ? static_cast<std::uint8_t>(actor.character) : 0);
            writer.AppendDword(active ? actor.selectionTick : 0);
            const auto& latestInput = actor.inputHistory[actor.inputTick % World::RemotePlayerActor::InputHistorySize];
            const bool hasInput = active && actor.hasInput && latestInput.tick == actor.inputTick;
            writer.AppendByte(hasInput ? 1 : 0);
            const PlayerInputMessage* input = hasInput ? &latestInput : nullptr;
            writer.AppendDword(input != nullptr ? input->tick : 0);
            writer.AppendWord(input != nullptr ? input->buttons : 0);
            writer.AppendByte(input != nullptr ? static_cast<std::uint8_t>(input->stickX) : 0);
            writer.AppendByte(input != nullptr ? static_cast<std::uint8_t>(input->stickY) : 0);
        }
        return writer.Data();
    }

} // namespace

bool CaptureEngineStateCheckpoint(std::uint32_t simulationTick, GameCheckpoint& checkpoint) {
    checkpoint = {};
    if (gGameStatusPtr == nullptr)
        return false;
    checkpoint.simulationTick = simulationTick;
    checkpoint.sceneId = (static_cast<std::uint32_t>(static_cast<std::uint16_t>(gGameStatusPtr->areaID)) << 16)
        | static_cast<std::uint16_t>(gGameStatusPtr->mapID);
    checkpoint.stateBytes = SerializeLiveEngineState();
    checkpoint.stateHash = Digest(checkpoint.stateBytes);
    return !checkpoint.stateBytes.empty() && checkpoint.stateBytes.size() <= MaxCheckpointStateBytes
        && ValidateEngineStateCheckpoint(checkpoint);
}

bool ValidateEngineStateCheckpoint(const GameCheckpoint& checkpoint) {
    if (checkpoint.schemaVersion != CheckpointSchemaVersion || checkpoint.stateBytes.size() < 10
        || checkpoint.stateBytes.size() > MaxCheckpointStateBytes)
    {
        return false;
    }

    const auto& state = checkpoint.stateBytes;
    const std::uint16_t stateSchema = static_cast<std::uint16_t>((state[0] << 8) | state[1]);
    const std::uint16_t areaId = static_cast<std::uint16_t>((state[6] << 8) | state[7]);
    const std::uint16_t mapId = static_cast<std::uint16_t>((state[8] << 8) | state[9]);
    const std::uint32_t sceneId = (static_cast<std::uint32_t>(areaId) << 16) | mapId;
    return stateSchema == 2 && sceneId == checkpoint.sceneId && Digest(state) == checkpoint.stateHash;
}

} // namespace PaperBoat::Online
