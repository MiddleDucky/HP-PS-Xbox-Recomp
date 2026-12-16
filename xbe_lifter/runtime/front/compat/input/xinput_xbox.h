#pragma once
#include <stdint.h>

#define XBOX_MAX_CONTROLLERS 4
#define XBOX_GAMEPAD_DPAD_UP     0x0001
#define XBOX_GAMEPAD_DPAD_DOWN   0x0002
#define XBOX_GAMEPAD_DPAD_LEFT   0x0004
#define XBOX_GAMEPAD_DPAD_RIGHT  0x0008
#define XBOX_GAMEPAD_START       0x0010
#define XBOX_GAMEPAD_BACK        0x0020
#define XBOX_GAMEPAD_LEFT_THUMB  0x0040
#define XBOX_GAMEPAD_RIGHT_THUMB 0x0080
#define XBOX_ANALOG_BUTTON_THRESHOLD 30

typedef struct XBOX_GAMEPAD {
    uint16_t wButtons;
    uint8_t bAnalogButtons[8];
    int16_t sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} XBOX_GAMEPAD;

typedef struct XBOX_INPUT_STATE {
    uint32_t dwPacketNumber;
    XBOX_GAMEPAD Gamepad;
} XBOX_INPUT_STATE;
