#include "RoomClient.hpp"

#if !defined(PLATFORM_IOS)
namespace PaperBoat::Online {

void SetRoomServiceURL(const std::string& url) {
    (void) url;
}

void FindMatch() {
}

void CancelMatch() {
}

void CreateRoom() {
}

void JoinRoom(const std::string& code) {
    (void) code;
}

void LeaveRoom() {
}

bool SendCharacterSelection(std::uint8_t, std::uint32_t) {
    return false;
}
bool SendPlayerInput(std::uint16_t, std::int8_t, std::int8_t, std::uint32_t) {
    return false;
}
bool SendGameCheckpoint(const GameCheckpoint&) {
    return false;
}
bool SendAuthoritativePlayerInput(std::uint8_t, std::uint16_t, std::int8_t, std::int8_t, std::uint32_t) {
    return false;
}

RoomSnapshot GetRoomSnapshot() {
    RoomSnapshot snapshot;
    snapshot.status = RoomStatus::Error;
    snapshot.message = "Online rooms are available in the iOS build";
    return snapshot;
}

} // namespace PaperBoat::Online
#endif
