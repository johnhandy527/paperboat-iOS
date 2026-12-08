#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum PaperBoatCharacterId {
    PAPERBOAT_CHARACTER_MARIO = 0,
    PAPERBOAT_CHARACTER_PEACH = 1,
    PAPERBOAT_CHARACTER_SHY_GUY = 2,
    PAPERBOAT_CHARACTER_DAISY = 3,
    PAPERBOAT_CHARACTER_WARIO = 4,
    PAPERBOAT_CHARACTER_WALUIGI = 5,
    PAPERBOAT_CHARACTER_YOSHI = 6,
    PAPERBOAT_CHARACTER_BIRDO = 7,
    PAPERBOAT_CHARACTER_PAULINE = 8,
    PAPERBOAT_CHARACTER_LUIGI = 9,
    PAPERBOAT_CHARACTER_BOWSER = 10,
};

#define PAPERBOAT_LUIGI_GROUND_SPEED_SCALE 0.98f
#define PAPERBOAT_LUIGI_JUMP_IMPULSE_SCALE 1.08f
#define PAPERBOAT_LUIGI_SPRING_JUMP_IMPULSE_SCALE 1.65f
#define PAPERBOAT_LUIGI_SPRING_JUMP_BUTTON_MASK 0x00000004u // N64 C-down

static inline int PaperBoat_ShouldTriggerLuigiSpringJump(uint8_t characterId, uint32_t pressedButtons) {
    return characterId == PAPERBOAT_CHARACTER_LUIGI
        && (pressedButtons & PAPERBOAT_LUIGI_SPRING_JUMP_BUTTON_MASK) != 0;
}

// Selects the local playable character. The value is validated against the
// shared CharacterId roster and advertised to the connected peer on the next
// authoritative input tick.
int PaperBoat_SetLocalCharacterId(uint8_t characterId);
uint8_t PaperBoat_GetLocalCharacterId(void);
void PaperBoat_QueueLuigiSpringJump(void);
int PaperBoat_ConsumeLuigiSpringJump(void);

#ifdef __cplusplus
}
#endif
