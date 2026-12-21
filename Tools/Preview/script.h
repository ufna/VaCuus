// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include "VaCuusScriptDocument.h"
#include <memory>
#include <chrono>
class PreviewProbe;
class PreviewMaterials;

class PreviewScript
{
public:
    PreviewScript(FVaCuusScriptDocument& document, const char* data, int width, int height, PreviewProbe& probe, const char* locale, PreviewMaterials& materials);
    int64_t HeapBytes() const;
    ~PreviewScript();
    void Flush();
    void UpdateModel(const char* patch);
    void InputDevice(const char* device);
    void ExcludeRenderTime(std::chrono::steady_clock::duration elapsed);
    void Tick(double milliseconds);
private:
    struct State;
    std::unique_ptr<State> state;
};
