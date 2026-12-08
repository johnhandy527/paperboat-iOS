#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Selects the local playable character. The value is validated against the
// shared CharacterId roster and advertised to the connected peer on the next
// authoritative input tick.
int PaperBoat_SetLocalCharacterId(uint8_t characterId);
uint8_t PaperBoat_GetLocalCharacterId(void);

#ifdef __cplusplus
}
#endif
