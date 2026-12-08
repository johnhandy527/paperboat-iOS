#pragma once
#include <libultraship/libultraship.h>
class OnlineRoomWindow : public Ship::GuiWindow {
 public:
  using GuiWindow::GuiWindow;
  void InitElement() override {}
  void DrawElement() override {}
  void UpdateElement() override {}
  void Draw() override;
 private:
  char mServiceURL[256] = {};
  char mRoomCode[24] = {};
  bool mInitialized = false;
};
