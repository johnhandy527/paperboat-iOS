#include "OnlineRoomWindow.h"
#include "RoomClient.hpp"
#include "port/world/RemotePlayerActors.h"
#include <array>

#include <cstdio>
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>

#include "port/ui/cvar_prefixes.h"

void OnlineRoomWindow::InitElement() {
}

void OnlineRoomWindow::UpdateElement() {
}

void OnlineRoomWindow::DrawElement() {
    auto snapshot = PaperBoat::Online::GetRoomSnapshot();
    if (!mInitialized) {
        const char* configured = CVarGetString(CVAR_SETTING("Online.ServiceURL"), "");
        std::snprintf(mServiceURL, sizeof(mServiceURL), "%s", configured);
        PaperBoat::Online::SetRoomServiceURL(mServiceURL);
        mInitialized = true;
    }

    ImGui::TextWrapped(
        "Create a private room or join a partner over the internet. Pair one iPad with one PC; both players need a compatible "
        "game revision and their own local ROM."
    );
    ImGui::Spacing();
    ImGui::TextUnformatted("Room service URL");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##room-service-url", mServiceURL, sizeof(mServiceURL))) {
        PaperBoat::Online::SetRoomServiceURL(mServiceURL);
    }

    if (ImGui::Button("Save service URL")) {
        CVarSetString(CVAR_SETTING("Online.ServiceURL"), mServiceURL);
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        PaperBoat::Online::SetRoomServiceURL(mServiceURL);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Use the HTTPS address of your deployed cross-platform room service.");
    ImGui::Separator();

    snapshot = PaperBoat::Online::GetRoomSnapshot();
    if (snapshot.status == PaperBoat::Online::RoomStatus::Searching) {
        ImGui::TextWrapped("Searching for a compatible PC or iPad player...");
        if (ImGui::Button("Cancel matchmaking", ImVec2(-1, 0))) {
            PaperBoat::Online::CancelMatch();
        }
    } else if (!snapshot.roomCode.empty()) {
        if (snapshot.status == PaperBoat::Online::RoomStatus::Connected) {
            ImGui::Text("Connected as Player %u (%s)", snapshot.playerIndex + 1, snapshot.role.c_str());
        } else {
            ImGui::TextWrapped("Room allocated; connecting to relay...");
        }
        ImGui::Text("Room code: %s", snapshot.roomCode.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy")) {
            ImGui::SetClipboardText(snapshot.roomCode.c_str());
        }
        ImGui::Text("Members: %u / 2", snapshot.members);
        if (snapshot.status == PaperBoat::Online::RoomStatus::Connected) {
            static const std::array<const char*, 11> characterNames { "Mario",   "Peach",   "Shy Guy", "Daisy",
                                                                      "Wario",   "Waluigi", "Yoshi",   "Birdo",
                                                                      "Pauline", "Luigi",   "Bowser" };
            ImGui::Separator();
            ImGui::Text("Player %u character", snapshot.playerIndex + 1);
            if (ImGui::Combo(
                    "##paperboat-character", &mSelectedCharacter, characterNames.data(),
                    static_cast<int>(characterNames.size())
                ))
            {
                if (PaperBoat::Online::SendCharacterSelection(
                        static_cast<std::uint8_t>(mSelectedCharacter), PaperBoat_GetSimulationTick()
                    ))
                {
                    mHasSentCharacter = true;
                }
            } else if (!mHasSentCharacter) {
                mHasSentCharacter = PaperBoat::Online::SendCharacterSelection(
                    static_cast<std::uint8_t>(mSelectedCharacter), PaperBoat_GetSimulationTick()
                );
            }
            ImGui::TextDisabled("Selection is sent to the room relay; remote actor simulation hookup is engine-side.");
        }
        if (ImGui::Button("Leave room")) {
            PaperBoat::Online::LeaveRoom();
            mHasSentCharacter = false;
        }
    } else {
        const bool busy = snapshot.status == PaperBoat::Online::RoomStatus::Requesting
            || snapshot.status == PaperBoat::Online::RoomStatus::Connecting;
        ImGui::BeginDisabled(busy);
        ImGui::TextUnformatted("Automatic matchmaking");
        if (ImGui::Button("Find Match", ImVec2(-1, 0))) {
            CVarSetString(CVAR_SETTING("Online.ServiceURL"), mServiceURL);
            PaperBoat::Online::SetRoomServiceURL(mServiceURL);
            PaperBoat::Online::FindMatch();
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("Private room");
        ImGui::TextUnformatted("Create a room");
        if (ImGui::Button("Create room", ImVec2(-1, 0))) {
            CVarSetString(CVAR_SETTING("Online.ServiceURL"), mServiceURL);
            PaperBoat::Online::SetRoomServiceURL(mServiceURL);
            PaperBoat::Online::CreateRoom();
        }

        ImGui::Spacing();
        ImGui::TextUnformatted("Join a room");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##room-code", mRoomCode, sizeof(mRoomCode), ImGuiInputTextFlags_CharsUppercase);
        if (ImGui::Button("Join room", ImVec2(-1, 0))) {
            CVarSetString(CVAR_SETTING("Online.ServiceURL"), mServiceURL);
            PaperBoat::Online::SetRoomServiceURL(mServiceURL);
            PaperBoat::Online::JoinRoom(mRoomCode);
        }
        ImGui::EndDisabled();
    }

    snapshot = PaperBoat::Online::GetRoomSnapshot();
    if (!snapshot.message.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", snapshot.message.c_str());
    }
}
