#include "CoopProtocol.hpp"
#include "HostTickCoordinator.hpp"

#include <cstdint>
#include <iostream>
#include <vector>

using namespace PaperBoat::Online;

namespace {

bool Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        return false;
    }
    return true;
}

Envelope MakeEnvelope() {
    Envelope envelope;
    envelope.type = MessageType::PartnerCommand;
    envelope.sessionId[0] = 0x11;
    envelope.senderId[0] = 0x22;
    envelope.sequence = 7;
    envelope.payload = {0x01, 0x02, 0x03, 0xFE};
    return envelope;
}

} // namespace

int main() {
    bool ok = true;
    const Envelope original = MakeEnvelope();
    std::vector<std::uint8_t> frame;
    ok &= Check(EncodeEnvelope(original, frame), "valid envelope encodes");
    ok &= Check(frame.size() == WireHeaderBytes + original.payload.size(), "wire size matches header and payload");

    Envelope decoded;
    ok &= Check(DecodeEnvelope(frame, decoded), "encoded envelope decodes");
    ok &= Check(decoded.protocolVersion == original.protocolVersion &&
                decoded.type == original.type &&
                decoded.sessionId == original.sessionId &&
                decoded.senderId == original.senderId &&
                decoded.sequence == original.sequence &&
                decoded.payload == original.payload, "round trip preserves every field");

    auto truncated = frame;
    truncated.pop_back();
    ok &= Check(!DecodeEnvelope(truncated, decoded), "truncated frame is rejected");

    auto trailing = frame;
    trailing.push_back(0);
    ok &= Check(!DecodeEnvelope(trailing, decoded), "trailing bytes are rejected");

    auto badMagic = frame;
    badMagic[0] = 0;
    ok &= Check(!DecodeEnvelope(badMagic, decoded), "bad magic is rejected");

    auto badVersion = frame;
    badVersion[5] = 2;
    ok &= Check(!DecodeEnvelope(badVersion, decoded), "unsupported version is rejected");

    auto badType = frame;
    badType[6] = 0xFF;
    ok &= Check(!DecodeEnvelope(badType, decoded), "unknown message type is rejected");

    auto badFlags = frame;
    badFlags[7] = 1;
    ok &= Check(!DecodeEnvelope(badFlags, decoded), "reserved flags are rejected");

    auto zeroSequence = frame;
    for (std::size_t i = 40; i < 48; ++i) zeroSequence[i] = 0;
    ok &= Check(!DecodeEnvelope(zeroSequence, decoded), "zero sequence is rejected");

    Envelope oversized = original;
    oversized.payload.resize(MaxPayloadBytes + 1);
    ok &= Check(!EncodeEnvelope(oversized, frame), "oversized payload is rejected");

    Envelope noSession = original;
    noSession.sessionId.fill(0);
    ok &= Check(!EncodeEnvelope(noSession, frame), "zero session identifier is rejected");


    CharacterSelectionMessage selection {2, 8, 0x01020304};
    std::vector<std::uint8_t> selectionPayload;
    ok &= Check(EncodeCharacterSelection(selection, selectionPayload), "character selection payload encodes");
    CharacterSelectionMessage decodedSelection;
    ok &= Check(DecodeCharacterSelection(selectionPayload, decodedSelection), "character selection payload decodes");
    ok &= Check(decodedSelection.playerIndex == selection.playerIndex &&
                decodedSelection.characterId == selection.characterId &&
                decodedSelection.effectiveTick == selection.effectiveTick, "character selection round trip preserves fields");
    auto invalidSelection = selection;
    invalidSelection.characterId = 11;
    ok &= Check(!EncodeCharacterSelection(invalidSelection, selectionPayload), "unknown character selection is rejected");
    ok &= Check(!DecodeCharacterSelection(std::vector<std::uint8_t>{0, 11, 0, 0, 0, 1}, decodedSelection),
                "unknown character selection payload is rejected");

    PlayerInputMessage input {1, 0x1234, -100, 97, 0x10203040};
    std::vector<std::uint8_t> inputPayload;
    ok &= Check(EncodePlayerInput(input, inputPayload), "player input payload encodes");
    PlayerInputMessage decodedInput;
    ok &= Check(DecodePlayerInput(inputPayload, decodedInput), "player input payload decodes");
    ok &= Check(decodedInput.playerIndex == input.playerIndex &&
                decodedInput.buttons == input.buttons &&
                decodedInput.stickX == input.stickX &&
                decodedInput.stickY == input.stickY &&
                decodedInput.tick == input.tick, "player input round trip preserves fields");
    auto invalidInput = input;
    invalidInput.playerIndex = 4;
    ok &= Check(!EncodePlayerInput(invalidInput, inputPayload), "out-of-range player input is rejected");
    inputPayload.pop_back();
    ok &= Check(!DecodePlayerInput(inputPayload, decodedInput), "truncated player input is rejected");

    Envelope gameplay = original;
    gameplay.type = MessageType::PlayerInput;
    ok &= Check(EncodeEnvelope(gameplay, frame), "player input envelope type is accepted");
    gameplay.type = MessageType::CharacterSelection;
    ok &= Check(EncodeEnvelope(gameplay, frame), "character selection envelope type is accepted");


    GameCheckpoint checkpoint;
    checkpoint.simulationTick = 0x0102030405060708ULL;
    checkpoint.sceneId = 0x10203040;
    checkpoint.stateHash[0] = 0xA5;
    checkpoint.stateBytes = {0x10, 0x20, 0x30};
    std::vector<std::uint8_t> checkpointPayload;
    ok &= Check(EncodeGameCheckpoint(checkpoint, checkpointPayload), "checkpoint encodes");
    GameCheckpoint decodedCheckpoint;
    ok &= Check(DecodeGameCheckpoint(checkpointPayload, decodedCheckpoint), "checkpoint decodes");
    ok &= Check(decodedCheckpoint.simulationTick == checkpoint.simulationTick
                && decodedCheckpoint.sceneId == checkpoint.sceneId
                && decodedCheckpoint.stateHash == checkpoint.stateHash
                && decodedCheckpoint.stateBytes == checkpoint.stateBytes, "checkpoint round trip preserves state metadata and bytes");
    auto malformedCheckpoint = checkpointPayload;
    malformedCheckpoint[2] = 1;
    ok &= Check(!DecodeGameCheckpoint(malformedCheckpoint, decodedCheckpoint), "reserved checkpoint flags are rejected");
    malformedCheckpoint = checkpointPayload;
    malformedCheckpoint.pop_back();
    ok &= Check(!DecodeGameCheckpoint(malformedCheckpoint, decodedCheckpoint), "truncated checkpoint is rejected");
    GameCheckpoint noDigest = checkpoint;
    noDigest.stateHash.fill(0);
    ok &= Check(!EncodeGameCheckpoint(noDigest, checkpointPayload), "checkpoint without a digest is rejected");

    HostTickCoordinator authority(100);
    PlayerInputMessage futureInput {1, 0x0003, -12, 34, 102};
    ok &= Check(authority.SubmitInput(1, futureInput), "authenticated player input within future window is accepted");
    ok &= Check(!authority.SubmitInput(2, futureInput), "input cannot claim another authenticated player slot");
    ok &= Check(!authority.SubmitInput(1, futureInput), "duplicate input for a tick is rejected");
    ok &= Check(!authority.SubmitInput(1, {1, 0, 0, 0, 100}), "stale input is rejected");
    ok &= Check(!authority.SubmitInput(1, {1, 0, 0, 0, 221}), "input beyond future window is rejected");
    auto tick101 = authority.AdvanceTick();
    ok &= Check(authority.CurrentTick() == 101 && !tick101[1].has_value(), "host advances exactly one authoritative tick");
    auto tick102 = authority.AdvanceTick();
    ok &= Check(authority.CurrentTick() == 102 && tick102[1].has_value()
                && tick102[1]->buttons == futureInput.buttons, "input is emitted only on its assigned authoritative tick");
    ok &= Check(!authority.SubmitInput(1, futureInput), "input for an already simulated tick is rejected");

    return ok ? 0 : 1;
}
