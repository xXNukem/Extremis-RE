#pragma once

#include "extremis/render/first_person/presentation/requested_video_size.h"

enum class LightingMode : unsigned { Off, Original, Vortex };

struct VideoPreferences {
    static constexpr unsigned minFov=60, maxFov=120, fovStep=5;
    unsigned aspectChoice = 3; // AUTO
    bool fisheyeEnabled = false;
    bool floorAndCeiling = true;
    LightingMode lighting = LightingMode::Original;
    bool enhancedGore = false;
    unsigned fovDegrees = 70; // Original 4:3 horizontal field of view.
    bool effectiveGore(const char* overrideValue) const {
        if(overrideValue && (overrideValue[0]=='0' || overrideValue[0]=='1') && !overrideValue[1])
            return overrideValue[0]=='1';
        return enhancedGore;
    }
};

inline constexpr int maxDosResolutionScale = 24;

struct VideoRenderMode {
    int renderScale = 1;
    bool nativeMax = false;
    int nativeWidth = 0;
    int nativeHeight = 0;
    RequestedVideoSize requestedSize;
};

struct VideoRenderSettings {
    VideoPreferences preferences;
    VideoRenderMode mode;
};
