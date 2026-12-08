#pragma once

#include <libultraship/libultraship.h>

class OnlineRoomWindow : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override;
    void DrawElement() override;
    void UpdateElement() override;

  private:
    char mServiceURL[256] = {};
    char mRoomCode[24] = {};
    bool mInitialized = false;
    int mSelectedCharacter = 0;
    bool mHasSentCharacter = false;
    bool mCharacterSelectionInitialized = false;
};
