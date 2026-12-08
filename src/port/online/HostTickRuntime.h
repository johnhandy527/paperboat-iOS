#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void PaperBoat_QueueHostInput(uint8_t playerIndex, uint16_t buttons, int8_t stickX, int8_t stickY);
void PaperBoat_AdvanceHostTick(uint32_t tick, uint16_t buttons, int8_t stickX, int8_t stickY);
void PaperBoat_PublishHostCheckpoint(uint32_t tick);\nuint32_t PaperBoat_GetSimulationTick(void);

#ifdef __cplusplus
}
#endif
