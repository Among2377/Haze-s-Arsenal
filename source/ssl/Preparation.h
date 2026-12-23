#pragma once
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

namespace HazeSSLPreparation
{
bool IsReady(RE::StaticFunctionTag*);
bool Request(RE::StaticFunctionTag*);
std::int32_t Status(RE::StaticFunctionTag*);
bool InstallLifecycle();
}
