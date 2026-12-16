#pragma once
#include <RmlUi/Core/RenderInterface.h>

namespace ui {

class UiRenderer : public Rml::RenderInterface {
public:
    virtual void Begin(void* cmd, int w, int h) = 0;
    virtual void End() = 0;
};

}
