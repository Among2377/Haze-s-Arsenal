#pragma once
#include "MarksmanshipMerchantPolicy.h"   // renamed (native has its own MerchantPolicy.h)
// purchase discounts now use Skyrim's merchant-specific PERK
// entry point. Retain the legacy Dynamic Prices Framework export because old
// installations may still register it, even multiple times through copied JSON.
// A neutral callback prevents double discounts without affecting other mods'
// callbacks. It deliberately reads no actor/item state and changes no GFx data.
extern "C" __declspec(dllexport) float HazeMarksmanshipBuyPrice(
    RE::Actor*,RE::InventoryEntryData*,std::uint16_t,
    RE::GFxValue&,bool)
{
    return 1.f;
}
