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
        void WriteU8(std::uint8_t value) {
            mBytes.push_back(value);
        }
        void WriteU16(std::uint16_t value) {
            WriteU8(static_cast<std::uint8_t>(value >> 8));
            WriteU8(static_cast<std::uint8_t>(value));
        }
        void WriteU32(std::uint32_t value) {
            WriteU8(static_cast<std::uint8_t>(value >> 24));
            WriteU8(static_cast<std::uint8_t>(value >> 16));
            WriteU8(static_cast<std::uint8_t>(value >> 8));
            WriteU8(static_cast<std::uint8_t>(value));
        }
        void WriteF32(float value) {
            WriteU32(std::bit_cast<std::uint32_t>(value));
        }
        const std::vector<std::uint8_t>& Bytes() const {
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
        writer.WriteF32(value.x);
        writer.WriteF32(value.y);
        writer.WriteF32(value.z);
    }

    void WritePlayerData(StateWriter& writer) {
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.bootsLevel));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.hammerLevel));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.curHP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.curMaxHP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.hardMaxHP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.curFP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.curMaxFP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.hardMaxFP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.maxBP));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.level));
        writer.WriteU8(gPlayerData.hasActionCommands ? 1 : 0);
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerData.coins));
        writer.WriteU8(gPlayerData.starPieces);
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.starPoints));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.curPartner));
        for (const auto& partner : gPlayerData.partners) {
            writer.WriteU8(partner.enabled);
            writer.WriteU8(static_cast<std::uint8_t>(partner.level));
            for (auto value : partner.unk_02)
                writer.WriteU16(static_cast<std::uint16_t>(value));
        }
        for (auto value : gPlayerData.keyItems)
            writer.WriteU16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.badges)
            writer.WriteU16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.invItems)
            writer.WriteU16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.storedItems)
            writer.WriteU16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.equippedBadges)
            writer.WriteU16(static_cast<std::uint16_t>(value));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.merleeSpellType));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.merleeCastsLeft));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerData.merleeTurnCount));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.maxStarPower));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerData.starPower));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerData.starBeamLevel));
        writer.WriteU16(gPlayerData.actionCommandAttempts);
        writer.WriteU16(gPlayerData.actionCommandSuccesses);
        writer.WriteU16(gPlayerData.hitsTaken);
        writer.WriteU16(gPlayerData.hitsBlocked);
        writer.WriteU16(gPlayerData.playerFirstStrikes);
        writer.WriteU16(gPlayerData.enemyFirstStrikes);
        writer.WriteU16(gPlayerData.powerBounces);
        writer.WriteU16(gPlayerData.battlesCount);
        writer.WriteU16(gPlayerData.battlesWon);
        writer.WriteU16(gPlayerData.fleeAttempts);
        writer.WriteU16(gPlayerData.battlesFled);
        writer.WriteU16(gPlayerData.trainingsDone);
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerData.walkingStepsTaken));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerData.runningStepsTaken));
        writer.WriteU32(gPlayerData.totalCoinsEarned);
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerData.idleFrameCounter));
        writer.WriteU32(gPlayerData.frameCounter);
        writer.WriteU16(gPlayerData.quizzesAnswered);
        writer.WriteU16(gPlayerData.quizzesCorrect);
        for (auto value : gPlayerData.partnerUnlockedTime)
            writer.WriteU32(static_cast<std::uint32_t>(value));
        for (auto value : gPlayerData.partnerUsedTime)
            writer.WriteU32(static_cast<std::uint32_t>(value));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerData.tradeEventStartTime));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerData.droTreeHintTime));
        writer.WriteU16(gPlayerData.starPiecesCollected);
        writer.WriteU16(gPlayerData.jumpGamePlays);
        writer.WriteU32(gPlayerData.jumpGameTotal);
        writer.WriteU16(gPlayerData.jumpGameRecord);
        writer.WriteU16(gPlayerData.smashGamePlays);
        writer.WriteU32(gPlayerData.smashGameTotal);
        writer.WriteU16(gPlayerData.smashGameRecord);
    }

    std::vector<std::uint8_t> SerializeLiveEngineState() {
        StateWriter writer;
        writer.WriteU16(2); // Engine gameplay snapshot schema.
        writer.WriteU32(static_cast<std::uint32_t>(get_game_mode()));

        // Current world identity and deterministic engine inputs.
        writer.WriteU16(static_cast<std::uint16_t>(gGameStatusPtr->areaID));
        writer.WriteU16(static_cast<std::uint16_t>(gGameStatusPtr->mapID));
        writer.WriteU16(static_cast<std::uint16_t>(gGameStatusPtr->entryID));
        writer.WriteU32(gGameStatusPtr->nextRNG);
        writer.WriteU16(gGameStatusPtr->frameCounter);
        for (std::size_t i = 0; i < 4; ++i) {
            writer.WriteU32(gGameStatusPtr->curButtons[i]);
            writer.WriteU32(gGameStatusPtr->pressedButtons[i]);
            writer.WriteU32(gGameStatusPtr->heldButtons[i]);
            writer.WriteU32(gGameStatusPtr->prevButtons[i]);
            writer.WriteU8(static_cast<std::uint8_t>(gGameStatusPtr->stickX[i]));
            writer.WriteU8(static_cast<std::uint8_t>(gGameStatusPtr->stickY[i]));
        }
        WriteVec3(writer, gGameStatusPtr->playerPos);
        writer.WriteF32(gGameStatusPtr->playerYaw);

        // Live player simulation: movement, jump integration, action and input state.
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.flags));
        writer.WriteU32(gPlayerStatus.animFlags);
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.curStateTime));
        WriteVec3(writer, gPlayerStatus.pushVel);
        WriteVec3(writer, gPlayerStatus.pos);
        writer.WriteF32(gPlayerStatus.groundAnglesXZ.x);
        writer.WriteF32(gPlayerStatus.groundAnglesXZ.y);
        writer.WriteF32(gPlayerStatus.jumpFromPos.x);
        writer.WriteF32(gPlayerStatus.jumpFromPos.z);
        writer.WriteF32(gPlayerStatus.landPos.x);
        writer.WriteF32(gPlayerStatus.landPos.z);
        writer.WriteF32(gPlayerStatus.jumpFromHeight);
        writer.WriteF32(gPlayerStatus.jumpApexHeight);
        writer.WriteF32(gPlayerStatus.curSpeed);
        writer.WriteF32(gPlayerStatus.walkSpeed);
        writer.WriteF32(gPlayerStatus.runSpeed);
        writer.WriteF32(gPlayerStatus.overlapPushAmount);
        writer.WriteF32(gPlayerStatus.groundNormalPitch);
        writer.WriteF32(gPlayerStatus.maxJumpSpeed);
        for (float value : gPlayerStatus.gravityIntegrator)
            writer.WriteF32(value);
        writer.WriteF32(gPlayerStatus.targetYaw);
        writer.WriteF32(gPlayerStatus.curYaw);
        writer.WriteF32(gPlayerStatus.overlapPushYaw);
        writer.WriteF32(gPlayerStatus.pitch);
        for (float value : gPlayerStatus.flipYaw)
            writer.WriteF32(value);
        writer.WriteF32(gPlayerStatus.heading);
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.trueAnimation));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.colliderHeight));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.colliderDiameter));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.actionState));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.prevActionState));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.actionSubstate));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.anim));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.timeInAir));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.peakJumpTime));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.curButtons));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.pressedButtons));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.heldButtons));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[0]));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[1]));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.inputBufPos));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.poundImpactDelay));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.peachDisguise));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.availableDisguiseType));
        writer.WriteU8(gPlayerStatus.curAlpha);
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.moveFrames));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerStatus.unk_60));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.hazardType));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.peachItemHeld));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerStatus.interactingWithID));
        writer.WriteF32(gPlayerStatus.spinRate);
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerStatus.camResetDelay));

        // Spin input/physics affects the next movement update.
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerSpinState.stopSoundTimer));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerSpinState.hasBufferedSpin));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerSpinState.hitWallTime));
        writer.WriteU8(static_cast<std::uint8_t>(gPlayerSpinState.spinCountdown));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerSpinState.prevActionState));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.x));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.y));
        writer.WriteF32(gPlayerSpinState.spinDirectionMagnitude);
        writer.WriteF32(gPlayerSpinState.spinDirection.x);
        writer.WriteF32(gPlayerSpinState.spinDirection.y);
        writer.WriteF32(gPlayerSpinState.inputMagnitude);
        writer.WriteF32(gPlayerSpinState.spinRate);
        writer.WriteF32(gPlayerSpinState.speedScale);
        writer.WriteF32(gPlayerSpinState.frictionScale);
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerSpinState.initialSpinTime));
        writer.WriteU16(static_cast<std::uint16_t>(gPlayerSpinState.fullSpeedSpinTime));
        writer.WriteU32(static_cast<std::uint32_t>(gPlayerSpinState.spinSoundID));

        // Persistent player progression and inventory are part of gameplay state.
        WritePlayerData(writer);

        // The network-controlled partner/remote actors are part of the same
        // host tick. Serialize their identity and most recent scheduled input
        // without copying the native actor structs or ring-buffer padding.
        for (std::uint8_t player = 0; player < MaxNetworkPlayers; ++player) {
            World::RemotePlayerActor actor;
            const bool active = World::GetRemotePlayerActor(player, actor);
            writer.WriteU8(active ? 1 : 0);
            writer.WriteU8(active ? static_cast<std::uint8_t>(actor.character) : 0);
            writer.WriteU32(active ? actor.selectionTick : 0);
            const auto& latestInput = actor.inputHistory[actor.inputTick % World::RemotePlayerActor::InputHistorySize];
            const bool hasInput = active && actor.hasInput && latestInput.tick == actor.inputTick;
            writer.WriteU8(hasInput ? 1 : 0);
            const PlayerInputMessage* input = hasInput ? &latestInput : nullptr;
            writer.WriteU32(input != nullptr ? input->tick : 0);
            writer.WriteU16(input != nullptr ? input->buttons : 0);
            writer.WriteU8(input != nullptr ? static_cast<std::uint8_t>(input->stickX) : 0);
            writer.WriteU8(input != nullptr ? static_cast<std::uint8_t>(input->stickY) : 0);
        }
        return writer.Bytes();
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
