#pragma once

#include "TestApiContract.h"

// Include from exactly one UFGNative translation unit (Plugin.cpp).
// This query only returns immutable implementation capabilities. It must not
// initialize gameplay state, inspect a session, or execute Wootest commands.
extern "C" __declspec(dllexport) std::uint32_t __cdecl Haze_GetTestBridgeContract() noexcept
{
    return hazeTestApi::currentContract;
}
