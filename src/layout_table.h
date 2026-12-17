#pragma once
// Radiance's game layout: every game value it depends on, found in the running build by layout::Table (layout.h;
// tools/patchsim/DESIGN.md). The same Resolve runs in the game and in the offline replay (tools/patchsim/replay), so
// each game patch can be replayed against it before players see it. A value that is not found is missing (never a
// stale number) and only the features that need it switch off.
#include "layout.h"

namespace rad_layout {

struct Layout {
    // ---- the light: the game's effect system, the frame's staging call, the player camera system ----
    uint8_t *fxCreate, *fxDestroy, *fxMove, *fxParameters, *fxLookup, *stage, *next, *isLocal, *system;
    uint8_t* nextCalls[8];
    int nextCallCount;
    uint8_t* localCall;
    uint64_t manager;                                       // renderer -> effect manager
    uint64_t capacity, bitmap, keys, values, records;       // effect system: the loaded-effect table
    uint64_t managerSystem, managerFree, managerEntries, managerEntryCount, entrySize, entryHandle;
    uint64_t recordSize, recordResource, useParameters;
    uint64_t resourceParticles, resourceParameters, resourceDefaults;
    uint64_t descriptionSize, descriptionType, descriptionRange;
    unsigned transformSlot; // RenderTransform's place in the camera system's row (1 + its index; the system is first)

    // ---- the in-game UI pass, its root, the HUD screen, the typing flag ----
    uint8_t* play;
    void** root;                       // G
    uint64_t rootOwner, ownerClient;   // G -> UI owner; *(owner) + ownerClient = the UI client
    uint64_t uiScreen, textInput, rootBundle;
    int screenPlaying;                 // keen::HudScreenType InGame

    // ---- the panel: own drawing (UI calls + bundle fields) ----
    uint8_t *uiBegin, *uiEnd, *uiSetSize, *uiBeginLayer, *uiEndLayer, *uiNamed, *uiOpaque, *uiBeginLabel, *uiEndLabel, *uiDraw, *uiLoca;
    uint64_t styleDefault, wordLegendary, wordOn, wordOff, wordBrightness, wordClose;
    uint64_t styleColour; // keen::UiCharacterStyle.color

    // ---- the panel: the game's Settings widgets ----
    uint8_t *slider, *option, *nineSlice, *uiCtx, *image, *fancyBox, *doButton;
    bool oldButton;
    uint64_t boxBackground, boxFrame, boxFrameColour, boxBackgroundColour, heading, buttonBackground, buttonGlow, buttonOrnament;
    uint64_t buttonOrnamentTint, buttonLabel, highlightColour, gradient, separator, nineSliceBorder, rowBackground, rowColour, outline;
    uint64_t hintList, hintCount;
    uint32_t textFormat;

    // ---- shared lights: hidden chat ----
    uint8_t *chatAppend, *chatSend;
    uint64_t sendChat, chatTextLength, chatAllowed, clientStore, uiClient;

    // ---- dusk to dawn ----
    uint64_t daytime, daySunrise, daySunset, dayNow; // game client -> Daytime; its fields (ns into the day)

    // ---- the area light rests in flight: the player's movement state, in the same camera row ----
    unsigned locomotionSlot; // DynamicNetworkLocomotion's place in the row
    uint64_t locomotionState; // its state byte; the keen::ecs::LocomotionState values by name:
    uint64_t stateFalling, stateFlying, stateGliding;

    // ---- features: true when every value they need was found ----
    bool light, flight, dusk, share, shareAll, hotkeys, typing, menu, native, words, frame, button;
};

extern Layout R;

void Resolve(layout::Table& t);

} // namespace rad_layout
