#include "CoopProtocol.hpp"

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

    const std::vector<std::uint8_t> golden {
        'P', 'B', 'M', 'C', 0x00, 0x01, 0x03, 0x00,
        0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x22, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07,
        0x00, 0x00, 0x00, 0x04, 0x01, 0x02, 0x03, 0xFE
    };
    ok &= Check(frame == golden, "v1 encoding matches the cross-language golden vector");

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

    auto zeroSender = frame;
    for (std::size_t i = 24; i < 40; ++i) zeroSender[i] = 0;
    ok &= Check(!DecodeEnvelope(zeroSender, decoded), "zero sender identifier is rejected");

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

    return ok ? 0 : 1;
}
