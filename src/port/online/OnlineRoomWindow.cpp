#include "OnlineRoomWindow.h"
#include "RoomClient.hpp"
#include <cstdio>
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include "port/ui/cvar_prefixes.h"

void OnlineRoomWindow::Draw() {
    if (!IsVisible()) return;
    auto snapshot=PaperBoat::Online::GetRoomSnapshot();
    if (!mInitialized) {
        const char* configured=CVarGetString(CVAR_SETTING("Online.ServiceURL"),"");
        std::snprintf(mServiceURL,sizeof(mServiceURL),"%s",configured);
        PaperBoat::Online::SetRoomServiceURL(mServiceURL);
        mInitialized=true;
    }
    ImGui::SetNextWindowSize(ImVec2(520,300),ImGuiCond_FirstUseEver);
    bool open=true;
    if (!ImGui::Begin("Online Room",&open,ImGuiWindowFlags_NoCollapse)) { ImGui::End(); if(!open) Hide(); return; }
    if(!open) Hide();
    ImGui::TextWrapped("Create a private room or join a partner over the internet. Both players need the same game build and their own local ROM.");
    ImGui::Spacing();
    ImGui::TextUnformatted("Room service URL");
    ImGui::SetNextItemWidth(-1);
    if(ImGui::InputText("##room-service-url",mServiceURL,sizeof(mServiceURL))) PaperBoat::Online::SetRoomServiceURL(mServiceURL);
    if(ImGui::Button("Save service URL")) {
        CVarSetString(CVAR_SETTING("Online.ServiceURL"),mServiceURL);
        CVarSave();
        PaperBoat::Online::SetRoomServiceURL(mServiceURL);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Use the HTTPS address of your deployed room service.");
    ImGui::Separator();
    snapshot=PaperBoat::Online::GetRoomSnapshot();
    if(snapshot.status==PaperBoat::Online::RoomStatus::Connected) {
        ImGui::Text("Connected as %s",snapshot.role.c_str());
        ImGui::Text("Room code: %s",snapshot.roomCode.c_str());
        ImGui::SameLine();
        if(ImGui::SmallButton("Copy")) ImGui::SetClipboardText(snapshot.roomCode.c_str());
        ImGui::Text("Members: %u / 2",snapshot.members);
        if(ImGui::Button("Leave room")) PaperBoat::Online::LeaveRoom();
    } else {
        ImGui::TextUnformatted("Create a room");
        if(ImGui::Button("Create room",ImVec2(-1,0))) {
            CVarSetString(CVAR_SETTING("Online.ServiceURL"),mServiceURL);
            PaperBoat::Online::SetRoomServiceURL(mServiceURL);
            PaperBoat::Online::CreateRoom();
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("Join a room");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##room-code",mRoomCode,sizeof(mRoomCode),ImGuiInputTextFlags_CharsUppercase);
        if(ImGui::Button("Join room",ImVec2(-1,0))) {
            CVarSetString(CVAR_SETTING("Online.ServiceURL"),mServiceURL);
            PaperBoat::Online::SetRoomServiceURL(mServiceURL);
            PaperBoat::Online::JoinRoom(mRoomCode);
        }
    }
    snapshot=PaperBoat::Online::GetRoomSnapshot();
    if(!snapshot.message.empty()) { ImGui::Spacing(); ImGui::TextWrapped("%s",snapshot.message.c_str()); }
    ImGui::End();
}
