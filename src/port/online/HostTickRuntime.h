#pragma once

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

void PaperBoat_QueueHostInput(std::uint8_t playerIndex, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY);
void PaperBoat_AdvanceHostTick(std::uint32_t tick, std::uint16_t buttons, std::int8_t stickX, std::int8_t stickY);
void PaperBoat_PublishHostCheckpoint(std::uint32_t tick);

#ifdef __cplusplus
}
#endif
