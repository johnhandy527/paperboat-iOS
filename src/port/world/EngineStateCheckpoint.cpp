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
        void U8(std::uint8_t value) {
            mBytes.push_back(value);
        }
        void U16(std::uint16_t value) {
            U8(static_cast<std::uint8_t>(value >> 8));
            U8(static_cast<std::uint8_t>(value));
        }
        void U32(std::uint32_t value) {
            U8(static_cast<std::uint8_t>(value >> 24));
            U8(static_cast<std::uint8_t>(value >> 16));
            U8(static_cast<std::uint8_t>(value >> 8));
            U8(static_cast<std::uint8_t>(value));
        }
        void F32(float value) {
            U32(std::bit_cast<std::uint32_t>(value));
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
        writer.F32(value.x);
        writer.F32(value.y);
        writer.F32(value.z);
    }

    void WritePlayerData(StateWriter& writer) {
        writer.U8(static_cast<std::uint8_t>(gPlayerData.bootsLevel));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.hammerLevel));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.curHP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.curMaxHP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.hardMaxHP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.curFP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.curMaxFP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.hardMaxFP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.maxBP));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.level));
        writer.U8(gPlayerData.hasActionCommands ? 1 : 0);
        writer.U16(static_cast<std::uint16_t>(gPlayerData.coins));
        writer.U8(gPlayerData.starPieces);
        writer.U8(static_cast<std::uint8_t>(gPlayerData.starPoints));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.curPartner));
        for (const auto& partner : gPlayerData.partners) {
            writer.U8(partner.enabled);
            writer.U8(static_cast<std::uint8_t>(partner.level));
            for (auto value : partner.unk_02)
                writer.U16(static_cast<std::uint16_t>(value));
        }
        for (auto value : gPlayerData.keyItems)
            writer.U16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.badges)
            writer.U16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.invItems)
            writer.U16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.storedItems)
            writer.U16(static_cast<std::uint16_t>(value));
        for (auto value : gPlayerData.equippedBadges)
            writer.U16(static_cast<std::uint16_t>(value));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.merleeSpellType));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.merleeCastsLeft));
        writer.U16(static_cast<std::uint16_t>(gPlayerData.merleeTurnCount));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.maxStarPower));
        writer.U16(static_cast<std::uint16_t>(gPlayerData.starPower));
        writer.U8(static_cast<std::uint8_t>(gPlayerData.starBeamLevel));
        writer.U16(gPlayerData.actionCommandAttempts);
        writer.U16(gPlayerData.actionCommandSuccesses);
        writer.U16(gPlayerData.hitsTaken);
        writer.U16(gPlayerData.hitsBlocked);
        writer.U16(gPlayerData.playerFirstStrikes);
        writer.U16(gPlayerData.enemyFirstStrikes);
        writer.U16(gPlayerData.powerBounces);
        writer.U16(gPlayerData.battlesCount);
        writer.U16(gPlayerData.battlesWon);
        writer.U16(gPlayerData.fleeAttempts);
        writer.U16(gPlayerData.battlesFled);
        writer.U16(gPlayerData.trainingsDone);
        writer.U32(static_cast<std::uint32_t>(gPlayerData.walkingStepsTaken));
        writer.U32(static_cast<std::uint32_t>(gPlayerData.runningStepsTaken));
        writer.U32(gPlayerData.totalCoinsEarned);
        writer.U16(static_cast<std::uint16_t>(gPlayerData.idleFrameCounter));
        writer.U32(gPlayerData.frameCounter);
        writer.U16(gPlayerData.quizzesAnswered);
        writer.U16(gPlayerData.quizzesCorrect);
        for (auto value : gPlayerData.partnerUnlockedTime)
            writer.U32(static_cast<std::uint32_t>(value));
        for (auto value : gPlayerData.partnerUsedTime)
            writer.U32(static_cast<std::uint32_t>(value));
        writer.U32(static_cast<std::uint32_t>(gPlayerData.tradeEventStartTime));
        writer.U32(static_cast<std::uint32_t>(gPlayerData.droTreeHintTime));
        writer.U16(gPlayerData.starPiecesCollected);
        writer.U16(gPlayerData.jumpGamePlays);
        writer.U32(gPlayerData.jumpGameTotal);
        writer.U16(gPlayerData.jumpGameRecord);
        writer.U16(gPlayerData.smashGamePlays);
        writer.U32(gPlayerData.smashGameTotal);
        writer.U16(gPlayerData.smashGameRecord);
    }

    std::vector<std::uint8_t> SerializeLiveEngineState() {
        StateWriter writer;
        writer.U16(2); // Engine gameplay snapshot schema.
        writer.U32(static_cast<std::uint32_t>(get_game_mode()));

        // Current world identity and deterministic engine inputs.
        writer.U16(static_cast<std::uint16_t>(gGameStatusPtr->areaID));
        writer.U16(static_cast<std::uint16_t>(gGameStatusPtr->mapID));
        writer.U16(static_cast<std::uint16_t>(gGameStatusPtr->entryID));
        writer.U32(gGameStatusPtr->nextRNG);
        writer.U16(gGameStatusPtr->frameCounter);
        for (std::size_t i = 0; i < 4; ++i) {
            writer.U32(gGameStatusPtr->curButtons[i]);
            writer.U32(gGameStatusPtr->pressedButtons[i]);
            writer.U32(gGameStatusPtr->heldButtons[i]);
            writer.U32(gGameStatusPtr->prevButtons[i]);
            writer.U8(static_cast<std::uint8_t>(gGameStatusPtr->stickX[i]));
            writer.U8(static_cast<std::uint8_t>(gGameStatusPtr->stickY[i]));
        }
        WriteVec3(writer, gGameStatusPtr->playerPos);
        writer.F32(gGameStatusPtr->playerYaw);

        // Live player simulation: movement, jump integration, action and input state.
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.flags));
        writer.U32(gPlayerStatus.animFlags);
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.curStateTime));
        WriteVec3(writer, gPlayerStatus.pushVel);
        WriteVec3(writer, gPlayerStatus.pos);
        writer.F32(gPlayerStatus.groundAnglesXZ.x);
        writer.F32(gPlayerStatus.groundAnglesXZ.y);
        writer.F32(gPlayerStatus.jumpFromPos.x);
        writer.F32(gPlayerStatus.jumpFromPos.z);
        writer.F32(gPlayerStatus.landPos.x);
        writer.F32(gPlayerStatus.landPos.z);
        writer.F32(gPlayerStatus.jumpFromHeight);
        writer.F32(gPlayerStatus.jumpApexHeight);
        writer.F32(gPlayerStatus.curSpeed);
        writer.F32(gPlayerStatus.walkSpeed);
        writer.F32(gPlayerStatus.runSpeed);
        writer.F32(gPlayerStatus.overlapPushAmount);
        writer.F32(gPlayerStatus.groundNormalPitch);
        writer.F32(gPlayerStatus.maxJumpSpeed);
        for (float value : gPlayerStatus.gravityIntegrator)
            writer.F32(value);
        writer.F32(gPlayerStatus.targetYaw);
        writer.F32(gPlayerStatus.curYaw);
        writer.F32(gPlayerStatus.overlapPushYaw);
        writer.F32(gPlayerStatus.pitch);
        for (float value : gPlayerStatus.flipYaw)
            writer.F32(value);
        writer.F32(gPlayerStatus.heading);
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.trueAnimation));
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.colliderHeight));
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.colliderDiameter));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.actionState));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.prevActionState));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.actionSubstate));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.anim));
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.timeInAir));
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.peakJumpTime));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.curButtons));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.pressedButtons));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.heldButtons));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[0]));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.stickAxis[1]));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.inputBufPos));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.poundImpactDelay));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.peachDisguise));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.availableDisguiseType));
        writer.U8(gPlayerStatus.curAlpha);
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.moveFrames));
        writer.U32(static_cast<std::uint32_t>(gPlayerStatus.unk_60));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.hazardType));
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.peachItemHeld));
        writer.U16(static_cast<std::uint16_t>(gPlayerStatus.interactingWithID));
        writer.F32(gPlayerStatus.spinRate);
        writer.U8(static_cast<std::uint8_t>(gPlayerStatus.camResetDelay));

        // Spin input/physics affects the next movement update.
        writer.U8(static_cast<std::uint8_t>(gPlayerSpinState.stopSoundTimer));
        writer.U8(static_cast<std::uint8_t>(gPlayerSpinState.hasBufferedSpin));
        writer.U8(static_cast<std::uint8_t>(gPlayerSpinState.hitWallTime));
        writer.U8(static_cast<std::uint8_t>(gPlayerSpinState.spinCountdown));
        writer.U32(static_cast<std::uint32_t>(gPlayerSpinState.prevActionState));
        writer.U32(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.x));
        writer.U32(static_cast<std::uint32_t>(gPlayerSpinState.bufferedStickAxis.y));
        writer.F32(gPlayerSpinState.spinDirectionMagnitude);
        writer.F32(gPlayerSpinState.spinDirection.x);
        writer.F32(gPlayerSpinState.spinDirection.y);
        writer.F32(gPlayerSpinState.inputMagnitude);
        writer.F32(gPlayerSpinState.spinRate);
        writer.F32(gPlayerSpinState.speedScale);
        writer.F32(gPlayerSpinState.frictionScale);
        writer.U16(static_cast<std::uint16_t>(gPlayerSpinState.initialSpinTime));
        writer.U16(static_cast<std::uint16_t>(gPlayerSpinState.fullSpeedSpinTime));
        writer.U32(static_cast<std::uint32_t>(gPlayerSpinState.spinSoundID));

        // Persistent player progression and inventory are part of gameplay state.
        WritePlayerData(writer);

        // The network-controlled partner/remote actors are part of the same
        // host tick. Serialize their identity and most recent scheduled input
        // without copying the native actor structs or ring-buffer padding.
        for (std::uint8_t player = 0; player < MaxNetworkPlayers; ++player) {
            World::RemotePlayerActor actor;
            const bool active = World::GetRemotePlayerActor(player, actor);
            writer.U8(active ? 1 : 0);
            writer.U8(active ? static_cast<std::uint8_t>(actor.character) : 0);
            writer.U32(active ? actor.selectionTick : 0);
            const bool hasInput = active && actor.hasInput;
            writer.U8(hasInput ? 1 : 0);
            const PlayerInputMessage* input = nullptr;
            if (hasInput) {
                const auto& candidate = actor.inputHistory[actor.inputTick % World::RemotePlayerActor::InputHistorySize];
                if (candidate.tick == actor.inputTick)
                    input = &candidate;
            }
            writer.U32(input != nullptr ? input->tick : 0);
            writer.U16(input != nullptr ? input->buttons : 0);
            writer.U8(input != nullptr ? static_cast<std::uint8_t>(input->stickX) : 0);
            writer.U8(input != nullptr ? static_cast<std::uint8_t>(input->stickY) : 0);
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
    return !checkpoint.stateBytes.empty() && checkpoint.stateBytes.size() <= MaxCheckpointStateBytes\n        && ValidateEngineStateCheckpoint(checkpoint);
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
