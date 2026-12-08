#pragma once

#include <cstdint>
#include <string>

namespace PaperBoat::Online {

struct GameCheckpoint;

enum class RoomStatus {
    Idle,
    Requesting,
    Connecting,
    Searching,
    Connected,
    Disconnected,
    Error
};

struct RoomSnapshot {
    RoomStatus status = RoomStatus::Idle;
    std::string serviceUrl;
    std::string roomCode;
    std::string role;
    std::uint32_t playerIndex = 0;
    std::string message;
    std::uint32_t members = 0;
};

void SetRoomServiceURL(const std::string& url);
void CreateRoom();
void FindMatch();
void CancelMatch();
void JoinRoom(const std::string& code);
void LeaveRoom();
RoomSnapshot GetRoomSnapshot();
bool SendCharacterSelection(std::uint8_t characterId, std::uint32_t effectiveTick);
bool SendPlayerInput(std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY, std::uint32_t tick);
bool SendGameCheckpoint(const GameCheckpoint& checkpoint);
bool SendAuthoritativePlayerInput(std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY, std::uint32_t tick);

} // namespace PaperBoat::Online
