#import <Foundation/Foundation.h>

extern "C" {
extern const char gBuildVersion[];
extern const char gGitCommitHash[];
}

#include "RoomClient.hpp"
#include "CoopProtocol.hpp"
#include "HostTickCoordinator.hpp"
#include "port/world/EngineStateCheckpoint.hpp"
#include "HostTickRuntime.h"
#include "port/world/RemotePlayerActors.hpp"

#include <array>
#include <mutex>
#include <vector>
#include <algorithm>
#include <cctype>

namespace PaperBoat::Online {
namespace {
std::mutex gMutex;
RoomSnapshot gSnapshot;
std::string gToken;
std::string gMatchToken;
std::string gSessionHex;
std::string gSenderHex;
NSURLSession* gSession = nil;
NSURLSessionWebSocketTask* gSocket = nil;
std::uint64_t gSequence = 1;

NSString* ToNSString(const std::string& value) {
    return [NSString stringWithUTF8String:value.c_str()] ?: @"";
}
std::string ToString(NSString* value) {
    if (value == nil) return {};
    const char* bytes = value.UTF8String;
    return bytes == nullptr ? std::string{} : std::string(bytes);
}
NSString* ClientBuildID() {
    return ToNSString(std::string("ios-") + gBuildVersion + "-" + gGitCommitHash + "-pbmc1");
}
bool IsValidRoomCode(const std::string& code) {
    if (code.size() != 8) return false;
    const std::string alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    return std::all_of(code.begin(), code.end(), [&alphabet](unsigned char character) {
        return alphabet.find(static_cast<char>(character)) != std::string::npos;
    });
}
bool IsHexID(const std::string& value) {
    return value.size() == 32 && std::all_of(value.begin(),value.end(),[](unsigned char c){return std::isxdigit(c)!=0;});
}
std::array<std::uint8_t,16> DecodeHexID(const std::string& value) {
    std::array<std::uint8_t,16> result{};
    for (std::size_t i=0;i<16;i++) result[i]=static_cast<std::uint8_t>(std::stoul(value.substr(i*2,2),nullptr,16));
    return result;
}
void SetError(const std::string& message) {
    std::lock_guard<std::mutex> lock(gMutex);
    gSnapshot.status=RoomStatus::Error;
    gSnapshot.message=message;
}
std::vector<std::uint8_t> MakeHelloFrame() {
    std::string role;
    std::array<std::uint8_t,16> session{},sender{};
    {
        std::lock_guard<std::mutex> lock(gMutex);
        role=gSnapshot.role;
        session=DecodeHexID(gSessionHex);
        sender=DecodeHexID(gSenderHex);
    }
    NSString* payloadText=[NSString stringWithFormat:@"{\"protocol_version\":1,\"role\":\"%@\"}",ToNSString(role)];
    NSData* payload=[payloadText dataUsingEncoding:NSUTF8StringEncoding];
    const std::size_t length=payload.length;
    std::vector<std::uint8_t> frame(52+length,0);
    frame[0]='P';frame[1]='B';frame[2]='M';frame[3]='C';
    frame[4]=0;frame[5]=1;frame[6]=1;frame[7]=0;
    std::copy(session.begin(),session.end(),frame.begin()+8);
    std::copy(sender.begin(),sender.end(),frame.begin()+24);
    const std::uint64_t seq=gSequence++;
    for(int i=0;i<8;i++) frame[40+i]=static_cast<std::uint8_t>(seq>>(56-i*8));
    frame[48]=static_cast<std::uint8_t>(length>>24);
    frame[49]=static_cast<std::uint8_t>(length>>16);
    frame[50]=static_cast<std::uint8_t>(length>>8);
    frame[51]=static_cast<std::uint8_t>(length);
    if(length>0) std::copy(static_cast<const std::uint8_t*>(payload.bytes),static_cast<const std::uint8_t*>(payload.bytes)+length,frame.begin()+52);
    return frame;
}
void ReceiveNext(NSURLSessionWebSocketTask* task) {
    [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage* message,NSError* error) {
        if(error!=nil) {
            std::lock_guard<std::mutex> lock(gMutex);
            if(gSocket==task) { gSnapshot.status=RoomStatus::Disconnected;gSnapshot.message="Relay disconnected";gSocket=nil; }
            return;
        }
        NSData* data=message.data;
        if(data.length>=WireHeaderBytes) {
            Envelope envelope;
            const auto* bytes=static_cast<const std::uint8_t*>(data.bytes);
            if(DecodeEnvelope(std::span<const std::uint8_t>(bytes,data.length),envelope)) {
                std::array<std::uint8_t,16> expectedSession{},localSender{};
                std::uint32_t localPlayer=0;
                {
                    std::lock_guard<std::mutex> lock(gMutex);
                    expectedSession=DecodeHexID(gSessionHex);
                    localSender=DecodeHexID(gSenderHex);
                    localPlayer=gSnapshot.playerIndex;
                }
                if(envelope.sessionId==expectedSession && envelope.senderId!=localSender) {
                    if(envelope.type==MessageType::CharacterSelection) {
                        CharacterSelectionMessage selection;
                        if(DecodeCharacterSelection(envelope.payload,selection) && selection.playerIndex!=localPlayer) {
                            World::ApplyRemoteCharacterSelection(selection);
                        }
                    } else if(envelope.type==MessageType::PlayerInput) {
                        PlayerInputMessage input;
                        if(DecodePlayerInput(envelope.payload,input) && input.playerIndex!=localPlayer) {
                            const RoomSnapshot room = GetRoomSnapshot();
                            if (room.role == "host") {
                                PaperBoat_QueueHostInput(input.playerIndex, input.buttons, input.stickX, input.stickY);
                            } else {
                                World::ApplyRemotePlayerInput(input);
                            }
                        }
                    } else if(envelope.type==MessageType::GameCheckpoint) {
                        GameCheckpoint checkpoint;
                        const RoomSnapshot room = GetRoomSnapshot();
                        if (room.role == "host"
                            || !DecodeGameCheckpoint(envelope.payload, checkpoint)
                            || !ValidateEngineStateCheckpoint(checkpoint)) {
                            SetError("Rejected invalid host checkpoint");
                        } else {
                            std::lock_guard<std::mutex> lock(gMutex);
                            gSnapshot.message = "Host checkpoint received at tick "
                                + std::to_string(checkpoint.simulationTick)
                                + "; payload checksum verified (engine restore is not yet implemented)";
                        }
                    } else if(envelope.type==MessageType::RoomState) {
                        NSData* stateData=[NSData dataWithBytes:envelope.payload.data() length:envelope.payload.size()];
                        NSDictionary* state=[NSJSONSerialization JSONObjectWithData:stateData options:0 error:nil];
                        NSNumber* members=state[@"members"];
                        if([members isKindOfClass:[NSNumber class]]) {
                            std::lock_guard<std::mutex> lock(gMutex);
                            gSnapshot.members=members.unsignedIntValue;
                            gSnapshot.status=RoomStatus::Connected;
                            gSnapshot.message="Connected to room relay";
                        }
                    }
                }
            }
        }
        ReceiveNext(task);
    }];
}
bool SendGameplayMessage(MessageType type,const std::vector<std::uint8_t>& payload) {
    NSURLSessionWebSocketTask* task=nil;
    Envelope envelope;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        if(gSocket==nil || gSnapshot.status!=RoomStatus::Connected) return false;
        task=gSocket;
        envelope.type=type;
        envelope.sessionId=DecodeHexID(gSessionHex);
        envelope.senderId=DecodeHexID(gSenderHex);
        envelope.sequence=gSequence++;
        envelope.payload=payload;
    }
    std::vector<std::uint8_t> frame;
    if(!EncodeEnvelope(envelope,frame)) return false;
    NSData* bytes=[NSData dataWithBytes:frame.data() length:frame.size()];
    [task sendMessage:[NSURLSessionWebSocketMessage messageWithData:bytes] completionHandler:^(NSError* error) {
        if(error!=nil) SetError("Could not send gameplay input to relay");
    }];
    return true;
}
void ConnectRelay(const std::string& relayURL,const std::string& token) {
    NSString* urlText=ToNSString(relayURL);
    if([urlText hasPrefix:@"https://"]) urlText=[@"wss://" stringByAppendingString:[urlText substringFromIndex:8]];
    else if([urlText hasPrefix:@"http://"]) urlText=[@"ws://" stringByAppendingString:[urlText substringFromIndex:7]];
    NSURL* url=[NSURL URLWithString:urlText];
    if(url==nil){SetError("Invalid relay URL");return;}
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];
    [request setValue:[@"Bearer " stringByAppendingString:ToNSString(token)] forHTTPHeaderField:@"Authorization"];
    NSURLSessionWebSocketTask* task=[gSession webSocketTaskWithRequest:request];
    {
        std::lock_guard<std::mutex> lock(gMutex);
        gSocket=task;
        gSnapshot.status=RoomStatus::Connecting;
        gSnapshot.message="Connecting to relay";
    }
    [task resume];
    std::vector<std::uint8_t> hello=MakeHelloFrame();
    NSData* helloData=[NSData dataWithBytes:hello.data() length:hello.size()];
    [task sendMessage:[NSURLSessionWebSocketMessage messageWithData:helloData] completionHandler:^(NSError* error) {
        if(error!=nil){SetError("Could not send protocol hello");return;}
        ReceiveNext(task);
    }];
}
void AcceptRoomResponse(NSDictionary* body) {
    std::string roomCode=ToString(body[@"room_code"]);
    std::string session=ToString(body[@"session_id"]);
    std::string sender=ToString(body[@"sender_id"]);
    std::string token=ToString(body[@"token"]);
    std::string role=ToString(body[@"role"]);
    std::string relay=ToString(body[@"relay_url"]);
    NSNumber* playerIndexValue=body[@"player_index"];
    if(roomCode.empty()||!IsHexID(session)||!IsHexID(sender)||token.empty()||relay.empty()
       ||![playerIndexValue isKindOfClass:[NSNumber class]]||playerIndexValue.unsignedIntValue>=4
       ||(playerIndexValue.unsignedIntValue==0&&role!="host")
       ||(playerIndexValue.unsignedIntValue>0&&role!="guest")) {
        SetError("Invalid room service response");return;
    }
    {std::lock_guard<std::mutex> lock(gMutex);gToken=token;gSessionHex=session;gSenderHex=sender;gSequence=1;gSnapshot.roomCode=roomCode;gSnapshot.role=role;gSnapshot.playerIndex=playerIndexValue.unsignedIntValue;gSnapshot.members=1;gSnapshot.status=RoomStatus::Connecting;}
    ConnectRelay(relay,token);
}
void PollMatchmaking() {
    std::string token,base;{std::lock_guard<std::mutex> lock(gMutex);token=gMatchToken;base=gSnapshot.serviceUrl;if(token.empty()||gSnapshot.status!=RoomStatus::Searching)return;}
    while(!base.empty()&&base.back()=='/')base.pop_back();
    NSURL* url=[NSURL URLWithString:ToNSString(base+"/v1/matchmaking/status")];if(url==nil){SetError("Invalid matchmaking URL");return;}
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];request.HTTPMethod=@"GET";[request setValue:[@"Bearer " stringByAppendingString:ToNSString(token)] forHTTPHeaderField:@"Authorization"];
    [gSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* response,NSError* error){
        if(error!=nil){SetError("Matchmaking status request failed");return;}
        NSDictionary* body=data==nil?nil:[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if([(NSHTTPURLResponse*)response statusCode]!=200||![body isKindOfClass:[NSDictionary class]]){SetError("Matchmaking ticket expired");return;}
        NSString* status=body[@"status"];
        if([status isEqualToString:@"matched"]){NSDictionary* room=body[@"room"];if(![room isKindOfClass:[NSDictionary class]]){SetError("Invalid matchmaking response");return;}{std::lock_guard<std::mutex> lock(gMutex);if(gMatchToken!=token||gSnapshot.status!=RoomStatus::Searching)return;gMatchToken.clear();}AcceptRoomResponse(room);return;}
        if(![status isEqualToString:@"searching"]){SetError("Unexpected matchmaking status");return;}
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1.5*NSEC_PER_SEC)),dispatch_get_main_queue(),^{PollMatchmaking();});
    }] resume];
}

void PerformRoomRequest(bool join,const std::string& code) {
    std::string base;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        base=gSnapshot.serviceUrl;
        gSnapshot.status=RoomStatus::Requesting;
        gSnapshot.message=join?"Joining room":"Creating room";
    }
    if(base.empty()){SetError("Set the room service URL first");return;}
    while(!base.empty()&&base.back()=='/') base.pop_back();
    NSString* endpoint=join?[NSString stringWithFormat:@"%@/v1/rooms/%@/join",ToNSString(base),ToNSString(code)]:[NSString stringWithFormat:@"%@/v1/rooms",ToNSString(base)];
    NSURL* url=[NSURL URLWithString:endpoint];
    if(url==nil){SetError("Invalid room service URL");return;}
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];
    request.HTTPMethod=@"POST";
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    if(!join) {
        request.HTTPBody=[NSJSONSerialization dataWithJSONObject:@{@"client_build":ClientBuildID()} options:0 error:nil];
    }
    NSURLSessionDataTask* task=[gSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* response,NSError* error) {
        if(error!=nil){SetError("Room service request failed");return;}
        NSInteger status=[(NSHTTPURLResponse*)response statusCode];
        NSDictionary* body=data==nil?nil:[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if(status<200||status>=300||![body isKindOfClass:[NSDictionary class]]) {
            NSString* codeText=[body isKindOfClass:[NSDictionary class]]?body[@"error"]:nil;
            SetError(codeText==nil?std::string("Room request rejected"):ToString(codeText));
            return;
        }
        AcceptRoomResponse(body);
    }];
    [task resume];
}
} // namespace

void SetRoomServiceURL(const std::string& url) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gSnapshot.status==RoomStatus::Connected||gSnapshot.status==RoomStatus::Connecting||gSnapshot.status==RoomStatus::Searching)return;
    gSnapshot.serviceUrl=url;
}
void FindMatch() {
    std::string base;{std::lock_guard<std::mutex> lock(gMutex);base=gSnapshot.serviceUrl;gSnapshot.status=RoomStatus::Requesting;gSnapshot.message="Finding a compatible player";}
    if(base.empty()){SetError("Set the room service URL first");return;}while(!base.empty()&&base.back()=='/')base.pop_back();
    NSURL* url=[NSURL URLWithString:ToNSString(base+"/v1/matchmaking/queue")];if(url==nil){SetError("Invalid matchmaking URL");return;}
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];request.HTTPMethod=@"POST";request.HTTPBody=[NSJSONSerialization dataWithJSONObject:@{@"client_build":ClientBuildID()} options:0 error:nil];[request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    [gSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* response,NSError* error){
        if(error!=nil){SetError("Could not enter matchmaking queue");return;}
        NSDictionary* body=data==nil?nil:[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];NSInteger code=[(NSHTTPURLResponse*)response statusCode];
        if((code!=200&&code!=202)||![body isKindOfClass:[NSDictionary class]]){SetError("Matchmaking request rejected");return;}
        NSString* status=body[@"status"];if([status isEqualToString:@"matched"]){AcceptRoomResponse(body[@"room"]);return;}
        std::string ticket=ToString(body[@"ticket"]);if(ticket.empty()){SetError("Matchmaking did not return a ticket");return;}
        {std::lock_guard<std::mutex> lock(gMutex);gMatchToken=ticket;gSnapshot.status=RoomStatus::Searching;gSnapshot.message="Searching for a compatible player";}
        PollMatchmaking();
    }] resume];
}
void CancelMatch() {
    std::string base,token;{std::lock_guard<std::mutex> lock(gMutex);base=gSnapshot.serviceUrl;token=gMatchToken;}
    if(base.empty()||token.empty())return;while(!base.empty()&&base.back()=='/')base.pop_back();
    NSURL* url=[NSURL URLWithString:ToNSString(base+"/v1/matchmaking/cancel")];if(url==nil){SetError("Invalid matchmaking URL");return;}
    NSMutableURLRequest* request=[NSMutableURLRequest requestWithURL:url];request.HTTPMethod=@"POST";[request setValue:[@"Bearer " stringByAppendingString:ToNSString(token)] forHTTPHeaderField:@"Authorization"];
    [gSession dataTaskWithRequest:request completionHandler:^(NSData* data,NSURLResponse* response,NSError* error){
        if(error!=nil){SetError("Could not cancel matchmaking");return;}
        NSInteger status=[(NSHTTPURLResponse*)response statusCode];
        if(status==409){PollMatchmaking();return;}
        if(status!=200){SetError("Matchmaking cancellation rejected");return;}
        std::lock_guard<std::mutex> lock(gMutex);
        if(gMatchToken==token){gMatchToken.clear();gSnapshot.status=RoomStatus::Idle;gSnapshot.message="Matchmaking cancelled";}
    }] resume];
}

bool SendCharacterSelection(std::uint8_t characterId,std::uint32_t effectiveTick) {\n    RoomSnapshot snapshot=GetRoomSnapshot();\n    CharacterSelectionMessage selection{static_cast<std::uint8_t>(snapshot.playerIndex),characterId,effectiveTick};\n    std::vector<std::uint8_t> payload;\n    return EncodeCharacterSelection(selection,payload) && SendGameplayMessage(MessageType::CharacterSelection,payload);\n}\nbool SendPlayerInput(std::uint16_t buttons,std::int8_t stickX,std::int8_t stickY,std::uint32_t tick) {\n    RoomSnapshot snapshot=GetRoomSnapshot();\n    PlayerInputMessage input{static_cast<std::uint8_t>(snapshot.playerIndex),buttons,stickX,stickY,tick};\n    std::vector<std::uint8_t> payload;\n    return EncodePlayerInput(input,payload) && SendGameplayMessage(MessageType::PlayerInput,payload);\n}\n\nbool SendAuthoritativePlayerInput(
    std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY, std::uint32_t tick
) {
    const RoomSnapshot snapshot = GetRoomSnapshot();
    if (snapshot.status != RoomStatus::Connected || snapshot.role != "host"
        || playerIndex >= MaxNetworkPlayers) return false;
    PlayerInputMessage input{playerIndex, buttons, stickX, stickY, tick};
    std::vector<std::uint8_t> payload;
    return EncodePlayerInput(input, payload) && SendGameplayMessage(MessageType::PlayerInput, payload);
}

bool SendGameCheckpoint(const GameCheckpoint& checkpoint) {
    const RoomSnapshot snapshot = GetRoomSnapshot();
    if (snapshot.status != RoomStatus::Connected || snapshot.role != "host") return false;
    std::vector<std::uint8_t> payload;
    return EncodeGameCheckpoint(checkpoint, payload)
        && SendGameplayMessage(MessageType::GameCheckpoint, payload);
}

void CreateRoom(){PerformRoomRequest(false,{});}
void JoinRoom(const std::string& code) {
    std::string normalized = code;
    normalized.erase(std::remove(normalized.begin(), normalized.end(), '-'), normalized.end());
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    if (!IsValidRoomCode(normalized)) {
        SetError("Enter a valid eight-character room code");
        return;
    }
    PerformRoomRequest(true, normalized);
}
void LeaveRoom(){
    std::string base,code,token;
    NSURLSessionWebSocketTask* socket=nil;
    {
        std::lock_guard<std::mutex> lock(gMutex);
        base=gSnapshot.serviceUrl;code=gSnapshot.roomCode;token=gToken;socket=gSocket;gMatchToken.clear();
        gSocket=nil;gToken.clear();gSessionHex.clear();gSenderHex.clear();
        gSnapshot.status=RoomStatus::Idle;gSnapshot.roomCode.clear();gSnapshot.role.clear();gSnapshot.members=0;gSnapshot.message="Left room";
    }
    [socket cancelWithCloseCode:NSURLSessionWebSocketCloseCodeNormalClosure reason:nil];\n    World::ResetRemotePlayerActors();
    if(!base.empty()&&!code.empty()&&!token.empty()) {
        while(!base.empty()&&base.back()=='/')base.pop_back();
        NSURL* url=[NSURL URLWithString:[NSString stringWithFormat:@"%@/v1/rooms/%@/leave",ToNSString(base),ToNSString(code)]];
        if(url!=nil){NSMutableURLRequest* req=[NSMutableURLRequest requestWithURL:url];req.HTTPMethod=@"POST";[req setValue:[@"Bearer " stringByAppendingString:ToNSString(token)] forHTTPHeaderField:@"Authorization"];[[gSession dataTaskWithRequest:req] resume];}
    }
}
RoomSnapshot GetRoomSnapshot(){
    std::lock_guard<std::mutex> lock(gMutex);
    if(gSession==nil) gSession=[NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration];
    return gSnapshot;
}
} // namespace PaperBoat::Online
