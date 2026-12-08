#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void PaperBoat_ResetRemotePlayerActors(void);
uint32_t PaperBoat_GetSimulationTick(void);
void PaperBoat_SendLocalPlayerInput(uint32_t tick, uint16_t buttons, int8_t stickX, int8_t stickY);
int PaperBoat_ApplyRemoteCharacterSelection(uint8_t playerIndex, uint8_t characterId, uint32_t effectiveTick);
int PaperBoat_ApplyRemotePlayerInput(uint8_t playerIndex, uint16_t buttons, int8_t stickX,
                                     int8_t stickY, uint32_t tick);
int PaperBoat_GetRemotePlayerCharacter(uint8_t playerIndex, uint8_t* characterId);
int PaperBoat_ConsumeRemotePlayerInput(uint8_t playerIndex, uint32_t tick,
                                       uint16_t* buttons, int8_t* stickX, int8_t* stickY);

#ifdef __cplusplus
}
#endif
