#pragma once
#include <cstdint>

namespace ui {

class UiRenderer;

bool F10Init(UiRenderer* renderer);
bool F10Ready();
void F10Frame(void* command_buffer);
void F10Message(unsigned msg, uintptr_t wp, intptr_t lp);

}
