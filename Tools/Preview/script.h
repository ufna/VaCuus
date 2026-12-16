// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once
#include "VaCuusScriptDocument.h"
#include <memory>
#include <chrono>

class PreviewScript
{
public:
    PreviewScript(FVaCuusScriptDocument& document, const char* data, int width, int height);
    ~PreviewScript();
    void Flush();
    void InputDevice(const char* device);
    void ExcludeRenderTime(std::chrono::steady_clock::duration elapsed);
    void Tick(double milliseconds);
private:
    struct State;
    std::unique_ptr<State> state;
};
