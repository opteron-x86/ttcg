#include "GameApp.h"
namespace preview {
void GameApp::shop(ImVec2 at, ImVec2 size) {
    const auto& s = member(state, "shop");
    text(at, label(s, "name"), 32, palette().accent);
    if (flag(s, "specialist"))
        text(at + ImVec2(0, 44) * scale, trs("shop.specialist", "Specialist card dealer"), 18, palette().muted);
    text(at + ImVec2(size.x - 360 * scale, 3 * scale),
         trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(number(s, "gold"))}}), 21,
         palette().ink);
    text(at + ImVec2(size.x - 360 * scale, 35 * scale),
         trFmt("shop.merchantGold", "Merchant: {amount} gold", {{"amount", std::to_string(number(s, "merchantGold"))}}),
         18, palette().muted);
    const char* tabIDs[]{"Buy", "Sell", "Buy back"};
    const std::string tabNames[]{trs("shop.buy", "Buy"), trs("shop.sell", "Sell"), trs("shop.buyBack", "Buy back")};
    // Bumpers, or Q and E, step through the three lists, as they do through the album's tabs.
    if (!popupBeforeFrame && !ImGui::GetIO().WantTextInput && !inspecting &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        const int step =
            (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false) ? 1 : 0) -
            (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false) ? 1 : 0);
        if (step) {
            shopTab = (shopTab + step + 3) % 3;
            shopSelected = -1;
            shopQuantity = 1;
        }
    }
    for (int i = 0; i < 3; ++i)
        if (chapter(tabIDs[i], tabNames[i], at + ImVec2(i * 120 * scale, 78 * scale), ImVec2(108, 42) * scale,
                    shopTab == i)) {
            shopTab = i;
            shopSelected = -1;
            shopQuantity = 1;
        }
    auto top = at + ImVec2(0, 144) * scale;
    const float right = AlbumLayout::preview * scale, gap = AlbumLayout::gap * scale, width = size.x - right - gap;
    const std::vector<std::string> tiers = tierChoices(trc("shop.allTiers", "All tiers")),
                                   rarityKeys{"", "Common", "Rare", "Epic", "Legendary"},
                                   rarities{trs("filter.allRarities", "All rarities"),
                                            std::string(locale.rarity("Common")), std::string(locale.rarity("Rare")),
                                            std::string(locale.rarity("Epic")),
                                            std::string(locale.rarity("Legendary"))};
    const float tierWidth = choiceWidth(tiers), rarityWidth = choiceWidth(rarities),
                filterX = width - tierWidth - rarityWidth - 12 * scale;
    const bool hasShopQuery = shopQuery[0] != 0;
    const float shopClearW = hasShopQuery ? 34 * scale : 0.f;
    ImGui::SetCursorScreenPos(top);
    ImGui::SetNextItemWidth(filterX - 18 * scale - shopClearW);
    ImGui::InputTextWithHint("##shop-search", trc("album.searchHint", "Search cards"), shopQuery, sizeof(shopQuery));
    if (hasShopQuery && button("clear-shop-search", "×", top + ImVec2(filterX - 48 * scale, 0), ImVec2(30, 38) * scale))
        shopQuery[0] = 0;
    ImGui::SetCursorScreenPos(top + ImVec2(filterX, 0));
    select("##shop-tier", shopTier, tiers, tierWidth);
    ImGui::SetCursorScreenPos(top + ImVec2(width - rarityWidth, 0));
    select("##shop-rarity", shopRarity, rarities, rarityWidth);
    top.y += 53 * scale;
    if (shopTab == 1) {
        ImGui::SetCursorScreenPos(top);
        select("##inventory", shopSurplus,
               {trs("shop.allCards", "All cards"), trs("shop.surplusCards", "Surplus cards")}, 180 * scale);
        if (shopSurplus)
            text(top + ImVec2(200, 8) * scale, trs("shop.surplusHint", "Keeps two standard copies of each card."), 15,
                 palette().muted, width - 200 * scale);
        top.y += 53 * scale;
    }
    std::vector<Json> rows;
    for (const auto& row : arrayMember(s, shopTab == 1 ? "sell" : "buy")) {
        const int id = number(row, "id", -1);
        if (id < 0 || id >= int(collection.cards.size() * 2)) continue;
        const auto& card = collection.cards[id % collection.cards.size()];
        Json r = row;
        if (shopTab == 1 && shopSurplus)
            r["count"] = number(row, "surplus");
        else if (shopTab == 2) {
            r["count"] = number(row, "buyback");
            r["price"] = number(row, "salePrice");
        }
        if (number(r, "count") <= 0 || shopTier && card.tier != shopTier ||
            shopRarity && card.rarity != rarityKeys[shopRarity])
            continue;
        if (shopQuery[0] &&
            lower(card.name + " " + card.englishName + " " + join(member(state["cards"][id], "groups")) + " " +
                  join(member(state["cards"][id], "affinities")) +
                  (id >= int(collection.cards.size()) ? " foil " + trs("card.foil", "Foil") : ""))
                    .find(lower(shopQuery)) == std::string::npos)
            continue;
        rows.push_back(std::move(r));
    }
    std::sort(rows.begin(), rows.end(), [&](const auto& a, const auto& b) {
        if (shopTab == 0 && flag(a, "featured") != flag(b, "featured")) return flag(a, "featured");
        const auto& x = collection.cards[number(a, "id") % collection.cards.size()];
        const auto& y = collection.cards[number(b, "id") % collection.cards.size()];
        return x.tier != y.tier                           ? x.tier < y.tier
               : number(a, "price") != number(b, "price") ? number(a, "price") < number(b, "price")
                                                          : x.name < y.name;
    });
    if (std::none_of(rows.begin(), rows.end(), [&](const auto& r) { return number(r, "id") == shopSelected; })) {
        shopSelected = rows.empty() ? -1 : number(rows.front(), "id");
        shopQuantity = 1;
    }
    ImGui::SetCursorScreenPos(top);
    ImGui::BeginChild("shop-cards", ImVec2(width, at.y + size.y - top.y), ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoScrollWithMouse);
    const float spacing = 17 * scale;
    const float gridWidth = ImGui::GetContentRegionAvail().x - 18 * scale;
    const int columns = std::max(2, int(gridWidth / (180 * scale)));
    const float w = (gridWidth - spacing * (columns - 1)) / columns, h = w / .75f, rowH = h + 70 * scale;
    const auto edges = gridScroll(rowH);
    ImGuiListClipper clip;
    clip.Begin((int(rows.size()) + columns - 1) / columns, rowH);
    int material = 0;
    while (clip.Step())
        for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
            const auto p = ImGui::GetCursorScreenPos() + ImVec2(5, 5) * scale;
            for (int col = 0; col < columns; ++col) {
                int index = row * columns + col;
                if (index >= int(rows.size())) break;
                const auto& entry = rows[index];
                const int id = number(entry, "id");
                const auto pos = p + ImVec2(col * (w + spacing), 0);
                ImGui::SetCursorScreenPos(pos);
                ImGui::PushID(id);
                if (ImGui::InvisibleButton("shop-card", ImVec2(w, h + 48 * scale), ImGuiButtonFlags_EnableNav)) {
                    shopSelected = id;
                    shopQuantity = 1;
                }
                if (shopSelected == id) preferFocus();
                if (inspectRequested()) inspectCard(id);
                displayCard(id, pos, ImVec2(w, h),
                            shopSelected == id || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible), -1,
                            MaterialSlot::gridSlot(material++));
                if (shopTab == 0 && flag(entry, "featured")) {
                    const std::string tag = trs("shop.featured", "Featured");
                    const float tw = font()->CalcTextSizeA(15 * scale, 1e5f, 0, tag.c_str()).x + 14 * scale;
                    const ImVec2 bp(pos.x + w - tw - 6 * scale, pos.y + 6 * scale);
                    auto* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(bp, bp + ImVec2(tw, 22 * scale), IM_COL32(14, 12, 8, 228), 11 * scale);
                    dl->AddRect(bp, bp + ImVec2(tw, 22 * scale), goldInk(), 11 * scale, 0, std::max(1.2f, scale));
                    text(bp + ImVec2(tw * .5f, 3 * scale), tag, 15, goldInk(), 0, true);
                }
                text(pos + ImVec2(0, h + 9 * scale),
                     trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(number(entry, "price"))}}),
                     18, palette().ink);
                text(pos + ImVec2(w - 57 * scale, h + 9 * scale), "×" + std::to_string(number(entry, "count")), 18,
                     palette().muted);
                ImGui::PopID();
            }
            ImGui::SetCursorScreenPos(p + ImVec2(0, rowH - 5 * scale - ImGui::GetStyle().ItemSpacing.y));
            ImGui::Dummy(ImVec2(1, 0));
        }
    if (rows.empty() && shopTab != 2)
        text(ImGui::GetCursorScreenPos() + ImVec2(12, 32) * scale,
             shopTab == 1 && shopSurplus
                 ? trs("shop.noSurplus", "No surplus cards. Choose All cards to see your collection.")
                 : trs("shop.noMatches", "No cards match these filters."),
             21, palette().muted, width - 24 * scale);
    gridFade(edges);
    ImGui::EndChild();
    const auto detail = at + ImVec2(size.x - right, 144 * scale);
    line(detail - ImVec2(gap / 2, 0), at + ImVec2(size.x - right - gap / 2, size.y));
    auto chosen =
        std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return number(r, "id") == shopSelected; });
    if (chosen == rows.end()) return;
    const auto& row = *chosen;
    const auto& card = collection.cards[shopSelected % collection.cards.size()];
    const bool wasFoil = selectedFoil;
    selectedFoil = shopSelected >= int(collection.cards.size());
    const float facts = factRows(card, {}, right, false, true);
    const float dw = std::min(right, (size.y - facts - 262 * scale) * .75f), dh = dw / .75f;
    auto art = detail + ImVec2((right - dw) / 2, 0);
    ImGui::SetCursorScreenPos(art);
    if (ImGui::InvisibleButton("shop-preview", ImVec2(dw, dh), ImGuiButtonFlags_EnableNav)) inspectCard(shopSelected);
    softShadow(art, ImVec2(dw, dh), 1, 10);
    displayCard(shopSelected, art, ImVec2(dw, dh), false, -1, MaterialSlot::single, 0, true);
    float y = art.y + dh + 14 * scale;
    if (!skinBand("band", ImVec2(detail.x, y), ImVec2(right, 40 * scale)))
        skinBand("selector", ImVec2(detail.x, y), ImVec2(right, 40 * scale));
    const float fit = std::min(19.f, 19.f * (right - 24 * scale) / std::max(1.f, capsWidth(card.name, 19, 1)));
    textCaps(ImVec2(detail.x + right / 2, y + (40 - fit * 1.25f) * .5f * scale), card.name, fit, palette().ink, 1,
             true);
    y += 44 * scale;
    y += factRows(card, ImVec2(detail.x + 2 * scale, y), right - 4 * scale, true, true) + 14 * scale;
    selectedFoil = wasFoil;
    const int price = number(row, "price");
    const int max = std::max(1, std::min({99, number(row, "count"), price ? 1000000 / price : 99}));
    shopQuantity = std::clamp(shopQuantity, 1, max);
    if (max > 1) {
        const bool editable = !pendingCommand && !flag(s, "pending");
        text(ImVec2(detail.x, y + 8 * scale), trs("shop.quantity", "Quantity"), 18, palette().muted);
        const auto controls = ImVec2(detail.x + right - 128 * scale, y);
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
        if (button("quantity-less", "−", controls, ImVec2(34, 34) * scale, false, editable && shopQuantity > 1))
            --shopQuantity;
        if (button("quantity-more", "+", controls + ImVec2(94, 0) * scale, ImVec2(34, 34) * scale, false,
                   editable && shopQuantity < max))
            ++shopQuantity;
        ImGui::PopItemFlag();
        text(controls + ImVec2(64, 7) * scale, std::to_string(shopQuantity), 21, palette().ink, 0, true);
        y += 48 * scale;
    }
    const bool sell = shopTab == 1;
    const int total = price * shopQuantity;
    const bool enough = number(s, sell ? "merchantGold" : "gold") >= total;
    const auto action = (sell           ? trs("shop.sell", "Sell")
                         : shopTab == 2 ? trs("shop.buyBack", "Buy back")
                                        : trs("shop.buy", "Buy")) +
                        " · " + trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(total)}});
    if (button("trade", action.c_str(), ImVec2(detail.x, y), ImVec2(right, 42 * scale), true,
               enough && !pendingCommand && !flag(s, "pending"))) {
        std::string warnings;
        const Json* owned = nullptr;
        for (const auto& r : arrayMember(s, "sell"))
            if (number(r, "id") == shopSelected) owned = &r;
        if (sell && owned) {
            if (number(*owned, "warnings") & 1) warnings += trs("shop.warn.unique", "This is a unique card.") + "\n";
            if (number(*owned, "warnings") & 2) warnings += trs("shop.warn.foil", "This copy is foil.") + "\n";
            if (number(*owned, "count") - shopQuantity < number(*owned, "reserved"))
                warnings +=
                    trs("shop.warn.emptyDeckSlot", "This sale will leave an empty slot in a saved deck.") + "\n";
            if (number(*owned, "lastHandAt") > 0 && shopQuantity >= number(*owned, "lastHandAt"))
                warnings += trs("shop.warn.notEnoughCards", "You won’t have enough cards for a game.");
        }
        const auto args = std::string(sell           ? "sell"
                                      : shopTab == 2 ? "buyback"
                                                     : "buy") +
                          " " + std::to_string(shopSelected) + " " + std::to_string(shopQuantity);
        if (!warnings.empty())
            confirm(trFmt("shop.confirmSell", "Sell {card} for {amount} gold?",
                          {{"card", card.name}, {"amount", std::to_string(total)}}),
                    warnings, "shop", args + " 1", trs("shop.sell", "Sell"));
        else
            send("shop", args + " 0");
    }
    if (!enough || flag(s, "pending"))
        text(ImVec2(detail.x, y + 56 * scale),
             flag(s, "pending") ? trs("shop.paymentPending", "Payment is pending. Reopen trading to retry.")
             : sell             ? trs("shop.merchantShortGold", "The merchant doesn't have enough gold.")
                                : trs("shop.playerShortGold", "You don't have enough gold."),
             18, palette().muted, right);
    // Under the gold totals, clear of the grid, the footer rule and the prompts.
    if (!label(s, "notice").empty())
        text(at + ImVec2(size.x - 360 * scale, 64 * scale), fitted(label(s, "notice"), 16, 360 * scale), 15,
             palette().accent);
}
}
