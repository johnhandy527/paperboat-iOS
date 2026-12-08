#include "RoomClient.hpp"

#if !defined(PLATFORM_IOS)
namespace PaperBoat::Online {
void SetRoomServiceURL(const std::string& url) { (void)url; }
void CreateRoom() {}
void JoinRoom(const std::string& code) { (void)code; }
void LeaveRoom() {}
RoomSnapshot GetRoomSnapshot() { RoomSnapshot s; s.status=RoomStatus::Error; s.message="Online rooms are available in the iOS build"; return s; }
} // namespace PaperBoat::Online
#endif
