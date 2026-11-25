#pragma once
#include <algorithm>
#include <set>
#include <string_view>
#include <vector>
namespace vendors {
inline std::vector<RE::TESFaction*> factions;
inline std::vector<RE::TESObjectREFR*> albumContainers;
// General-goods chest bases that no other kind of vendor uses. SkyPatcher adds the
// pack roll to them (SKSE/Plugins/SkyPatcher/container/Tessera TCG); Tessera only reads.
inline std::vector<RE::TESObjectCONT*> packChests;
inline RE::TESLevItem* packRoll{};
inline RE::TESFaction* generalGoodsRole{};
inline RE::TESFaction* albumSeller{};
// The vanilla role is a static dialogue fallback; mod service factions are
// discovered from their buying categories and receive one dialogue marker.
inline bool albumEligible(RE::Actor* actor) {
    if (!actor) return false;
    if (generalGoodsRole && actor->IsInFaction(generalGoodsRole)) return true;
    for (auto faction : factions)
        if (actor->IsInFaction(faction)) return true;
    return false;
}
inline unsigned tagAlbumSellers() {
    if (!albumSeller) return 0;
    auto* data = RE::TESDataHandler::GetSingleton();
    auto* enthir = data ? data->LookupForm<RE::TESNPC>(0x1C19C, "Skyrim.esm") : nullptr;
    auto* fethis = data ? data->LookupForm<RE::TESNPC>(0x018292, "Dragonborn.esm") : nullptr;
    unsigned count = 0;
    for (auto npc : data->GetFormArray<RE::TESNPC>()) {
        if (!npc || npc->IsInFaction(albumSeller)) continue;
        bool eligible = (npc == enthir || npc == fethis);
        for (auto faction : factions)
            if (npc->IsInFaction(faction)) {
                eligible = true;
                break;
            }
        if (eligible) {
            npc->factions.push_back({albumSeller, 0});
            ++count;
        }
    }
    return count;
}
// Inspect saved stock without generating leveled inventories in unopened chests.
template <class Change> unsigned removeLegacyAlbums(RE::TESBoundObject* album, Change change) {
    if (!album) return 0;
    unsigned changed = 0;
    for (auto container : albumContainers) {
        if (!container) continue;
        const auto items =
            container->GetInventoryCounts([&](RE::TESBoundObject& object) { return &object == album; }, true);
        const auto it = items.find(album);
        if (it != items.end() && it->second > 0 && change(container, -it->second)) ++changed;
    }
    return changed;
}
// Classify service factions by their actual buying categories, including mod
// factions. General goods must accept weapons, armor, books and household goods.
// This excludes food-only inns and specialist shops without naming any NPC.
// tools/build-skypatcher-packs.py applies the same rule to the official masters.
inline bool generalGoods(RE::TESFaction* faction) {
    if (!faction || !faction->IsVendor()) return false;
    const auto& data = faction->vendorData;
    if (!data.merchantContainer || !data.vendorSellBuyList) return false;
    for (auto id : {0x8F958u, 0x8F959u, 0x937A2u, 0x914E9u}) {
        auto keyword = RE::TESForm::LookupByID<RE::BGSKeyword>(id);
        if (!keyword) return false;
        const bool listed = data.vendorSellBuyList->HasForm(keyword);
        if (data.vendorValues.notBuySell ? listed : !listed) return false;
    }
    return true;
}
inline bool eligible(RE::Actor* actor) {
    if (!actor) return false;
    for (auto faction : factions)
        if (actor->IsInFaction(faction)) return true;
    return false;
}
// How many general-goods chest bases carry the pack roll. Ask once every plugin has
// handled kDataLoaded, since SkyPatcher patches then.
inline unsigned packsStocked() {
    if (!packRoll) return 0;
    return unsigned(std::ranges::count_if(packChests, [](auto base) { return base->GetObjectCount(packRoll) > 0; }));
}
// What Settings tells the player when no merchant has packs to sell.
inline constexpr std::string_view packNotice(unsigned stocked) {
    return stocked ? std::string_view{}
                   : "Merchants don't stock card packs. Tessera's packs reach them through SkyPatcher: install it, "
                     "and keep iEnableContainerPatching on in SkyPatcher.ini.";
}
inline void initialize(const char* plugin) {
    static bool initialized = false;
    if (initialized) return;
    auto data = RE::TESDataHandler::GetSingleton();
    generalGoodsRole = RE::TESForm::LookupByID<RE::TESFaction>(0x51599);
    albumSeller = data->LookupForm<RE::TESFaction>(0x882, plugin);
    packRoll = data->LookupForm<RE::TESLevItem>(0x880, plugin);
    auto keyword = data->LookupForm<RE::BGSKeyword>(0x881, plugin);
    if (!packRoll || !keyword) {
        SKSE::log::error("Missing vendor pack records");
        return;
    }
    std::set<RE::TESObjectCONT*> generalContainers, otherContainers;
    std::set<RE::TESObjectREFR*> generalReferences, otherReferences;
    for (auto faction : data->GetFormArray<RE::TESFaction>()) {
        if (!faction || !faction->IsVendor() || !faction->vendorData.vendorSellBuyList) continue;
        const bool general = generalGoods(faction);
        auto ref = faction->vendorData.merchantContainer;
        auto object = ref ? ref->GetBaseObject() : nullptr;
        auto base = object ? object->As<RE::TESObjectCONT>() : nullptr;
        if (ref && base)
            SKSE::log::debug("Vendor chest {:08X} at {}: base {:08X}, general goods {}", ref->GetFormID(),
                             static_cast<const void*>(ref), base->GetFormID(), general);
        if (general) {
            factions.push_back(faction);
            generalReferences.insert(ref);
            if (base) generalContainers.insert(base);
        } else {
            if (ref) otherReferences.insert(ref);
            if (base) otherContainers.insert(base);
        }
    }
    for (auto ref : generalReferences)
        if (!otherReferences.contains(ref)) albumContainers.push_back(ref);
    for (auto faction : factions) {
        // Inclusion lists need the pack category; blacklist vendors already accept it.
        auto& v = faction->vendorData;
        if (!v.vendorValues.notBuySell && !v.vendorSellBuyList->HasForm(keyword))
            v.vendorSellBuyList->forms.push_back(keyword);
        SKSE::log::debug("General-goods faction: {:08X}", faction->GetFormID());
    }
    // A chest base shared with an inn or a specialist would stock them too.
    for (auto base : generalContainers)
        if (!otherContainers.contains(base)) packChests.push_back(base);
    const auto tagged = tagAlbumSellers();
    SKSE::log::debug("Album dialogue: general-goods role {}, marker {}, tagged {} NPC bases",
                     generalGoodsRole != nullptr, albumSeller != nullptr, tagged);
    initialized = true;
    SKSE::log::info("Album sellers: {} service factions, {} general-goods chest bases", factions.size(),
                    packChests.size());
}
}
