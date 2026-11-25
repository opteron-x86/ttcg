#include "App.h"
#include <cstdio>

namespace preview {
void App::refreshFilter() {
    filter.text = query;
    visible = filter.results(collection.cards, collection.connected);
}
void App::cardGrid(ImVec2 at, ImVec2 size, bool changed) {
    ImGui::SetCursorScreenPos(at - ImVec2(5, 0) * scale);
    ImGui::BeginChild("catalog", ImVec2(size.x + 10 * scale, size.y), ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoScrollWithMouse);
    const float gap = 18 * scale, content = ImGui::GetContentRegionAvail().x - 24 * scale;
    const bool editing = screen == 3;
    const float target =
        editing ? std::array<float, 3>{150, 112, 84}[deckDensity] : std::array<float, 3>{185, 140, 104}[cardDensity];
    const int columns = std::clamp(int((content + gap) / (target * scale + gap)), 2, 10);
    const float w = (content - gap * (columns - 1)) / columns, h = w / .75f, rowH = h + gap;
    const auto edges = gridScroll(rowH, changed);
    const int count = int(visible.size());
    ImGuiListClipper clip;
    clip.Begin((count + columns - 1) / columns, rowH);
    int material = 0;
    while (clip.Step())
        for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
            const auto origin = ImGui::GetCursorScreenPos() + ImVec2(6, 6) * scale;
            for (int col = 0; col < columns; ++col) {
                const int item = row * columns + col;
                if (item >= count) break;
                const ImVec2 p = origin + ImVec2(col * (w + gap), 0);
                const int display = visible[item], id = display % int(collection.cards.size());
                const bool foil = display >= int(collection.cards.size());
                const auto& c = collection.cards[id];
                const bool known = !collection.connected || c.known[foil ? 1 : 0] || c.owned[foil ? 1 : 0] > 0;
                ImGui::PushID(display);
                ImGui::SetCursorScreenPos(p);
                if (ImGui::InvisibleButton("card", ImVec2(w, h), ImGuiButtonFlags_EnableNav)) {
                    selected = id;
                    selectedFoil = foil;
                    selectedPack = -1;
                }
                if (id == selected && foil == selectedFoil) preferFocus();
                const bool twice = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0);
                const bool held = ImGui::IsItemFocused();
                // In the deck editor a double click, Enter or X puts the card straight into the deck.
                // With the right-stick cursor showing, X means the card under it, as A and Y do.
                const bool aimed = ImGui::IsMousePosValid() ? ImGui::IsItemHovered() : held;
                if (editing && known && c.owned[foil ? 1 : 0] > 0 &&
                    (twice || (held && ImGui::IsKeyPressed(ImGuiKey_Enter, false)) ||
                     (aimed && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false)))) {
                    selected = id;
                    selectedFoil = foil;
                    addToDeck(c.id | (foil ? ttcg::foilFlag : 0));
                }
                if (known && ((ImGui::IsItemHovered() && twice && !editing) || inspectRequested(held)))
                    inspectCard(display, false);
                if (known && collection.connected && collection.writable && !collection.busy &&
                    c.owned[foil ? 1 : 0] > 0 && ImGui::BeginDragDropSource()) {
                    const auto key = c.id | (foil ? ttcg::foilFlag : 0);
                    ImGui::SetDragDropPayload("TESSERA_CARD", &key, sizeof(key));
                    dragCard(id, foil);
                    ImGui::EndDragDropSource();
                }
                const bool chosen = (id == selected && foil == selectedFoil && (screen != 0 || selectedPack < 0)) ||
                                    (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
                int targetSlot = deckSlot;
                if (editing && targetSlot < 0)
                    for (int s = 0; s < 5 && targetSlot < 0; ++s)
                        if (!collection.deck[s]) targetSlot = s;
                const auto cardKey = c.id | (foil ? ttcg::foilFlag : 0);
                const bool blockedByLimit =
                    editing && known && targetSlot >= 0 && !collection.canUse(cardKey, targetSlot);
                const int cardStart = ImGui::GetWindowDrawList()->VtxBuffer.Size;
                if (known)
                    card(id, p, ImVec2(w, h), chosen, foil && face.foil, -1, MaterialSlot::gridSlot(material++));
                else {
                    auto texture = assets.get(customBack);
                    ImGui::GetWindowDrawList()->AddImage(texture.id, p, p + ImVec2(w, h));
                    if (chosen)
                        ImGui::GetWindowDrawList()->AddRect(p - ImVec2(3, 3), p + ImVec2(w + 3, h + 3),
                                                            palette().accent);
                }
                if (blockedByLimit) fadeVertices(cardStart, .42f);
                if (editing && known) {
                    // A folded corner marks cards already in the deck.
                    const auto key = c.id | (foil ? ttcg::foilFlag : 0);
                    if (std::find(collection.deck.begin(), collection.deck.end(), key) != collection.deck.end()) {
                        const float u = w / 180.f, fold = 40 * u;
                        auto* draw = ImGui::GetWindowDrawList();
                        draw->AddTriangleFilled(p, p + ImVec2(fold, 0), p + ImVec2(0, fold), skin().value);
                        const ImVec2 tick[]{p + ImVec2(7, 15) * u, p + ImVec2(12, 20) * u, p + ImVec2(21, 8) * u};
                        draw->AddPolyline(tick, 3, IM_COL32(12, 12, 12, 255), 0, std::max(1.5f, 2.6f * u));
                    }
                }
                if (collection.connected && c.owned[foil ? 1 : 0] > 0) {
                    const auto label = "×" + std::to_string(c.owned[foil ? 1 : 0]);
                    // Small cards keep a readable count: the badge stops shrinking at the text floor.
                    const float unit = std::max(w / 180.f, AlbumLayout::smallestText * scale / 14.f * .8f),
                                pixels = 14 * unit;
                    const auto measure = font()->CalcTextSizeA(pixels, 1e5f, 0, label.c_str());
                    const auto extent = measure + ImVec2(10, 6) * unit;
                    // On the framed face the count sits in the top corner, clear of the plates and footer.
                    const auto badge = !face.legacy() ? p + ImVec2(w - 9 * unit - extent.x, 9 * unit)
                                                      : p + ImVec2(w - 5 * unit - extent.x, h * .75f - extent.y);
                    auto* draw = ImGui::GetWindowDrawList();
                    draw->AddRectFilled(badge, badge + extent, IM_COL32(12, 12, 12, 200), unit);
                    draw->AddRect(badge, badge + extent, (palette().accent & 0xffffff) | 0x46000000, unit);
                    draw->AddText(font(), pixels, badge + ImVec2(5, 3) * unit, IM_COL32(239, 228, 204, 255),
                                  label.c_str());
                }
                ImGui::PopID();
            }
            ImGui::SetCursorScreenPos(
                ImVec2(origin.x - 6 * scale, origin.y - 6 * scale + rowH - ImGui::GetStyle().ItemSpacing.y));
            ImGui::Dummy(ImVec2(0, 0));
        }
    if (count == 0)
        text(ImGui::GetCursorScreenPos() + ImVec2(10, 30) * scale, "No matching cards", 26, palette().muted);
    gridFade(edges);
    ImGui::EndChild();
}
void App::dragCard(int index, bool foil, int owner, CardContext context) {
    // This is the drag tooltip's own draw list, so the preview stays above the
    // destination and is not clipped by the source grid's scrolling region.
    const auto at = ImGui::GetCursorScreenPos() + ImVec2(6, 6) * scale;
    const ImVec2 size = ImVec2(138, 184) * scale;
    ImGui::Dummy(size + ImVec2(12, 12) * scale);
    card(index, at, size, false, foil && face.foil, owner, MaterialSlot::drag, false, context);
    dragPreviewDrawn = true;
}
bool App::addToDeck(ttcg::CardID id) {
    if (!collection.ready || !collection.writable || collection.busy) return false;
    // A chosen slot is replaced; otherwise the card fills the first empty one.
    int slot = deckSlot;
    for (int i = 0; slot < 0 && i < 5; ++i)
        if (!collection.deck[i]) slot = i;
    if (slot < 0) {
        collection.notice = "The deck is full. Choose the slot to replace first.";
        return false;
    }
    if (!collection.canUse(id, slot)) {
        collection.notice = "That card cannot fill this slot. Check your owned copies and the deck limit.";
        return false;
    }
    auto hand = collection.deck;
    hand[slot] = id;
    deckSlot = -1;
    soundCue("slot");
    request({{"action", "deck"}, {"cards", hand}});
    return true;
}
void App::decks(ImVec2 at, ImVec2 size) {
    // Three columns: the deck itself, the cards to choose from, and the card being considered.
    const bool editable = collection.ready && collection.writable && !collection.busy;
    const float side = AlbumLayout::deck * scale, right = AlbumLayout::preview * scale, gap = AlbumLayout::gap * scale;
    const ImVec2 mid = at + ImVec2(side + gap, 0);
    const float width = size.x - side - right - 2 * gap;
    auto* d = ImGui::GetWindowDrawList();
    const auto divider = [&](float x) { skinRule(ImVec2(x, at.y), ImVec2(x, at.y + size.y), .45f); };
    divider(at.x + side + gap * .5f);
    auto active = std::find_if(collection.decks.begin(), collection.decks.end(),
                               [&](const auto& deck) { return deck.id == collection.activeDeck; });
    if (renamingDeck && renamingDeckID != collection.activeDeck) renamingDeck = false;
    // Which deck, and what to do with it.
    if (renamingDeck) {
        ImGui::SetCursorScreenPos(at);
        ImGui::SetNextItemWidth(side);
        if (focusDeckName) {
            ImGui::SetKeyboardFocusHere();
            focusDeckName = false;
        }
        const bool enter = ImGui::InputText("##deck-title", deckName, sizeof(deckName),
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const bool cancel = ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false),
                   blur = ImGui::IsItemDeactivated();
        if (cancel)
            renamingDeck = false;
        else if (enter || blur) {
            if (editable && active != collection.decks.end() && ttcg::validDeckName(deckName) &&
                active->name != deckName)
                request({{"action", "rename"}, {"deckID", renamingDeckID}, {"name", deckName}});
            renamingDeck = false;
        }
    } else {
        std::vector<std::string> names;
        int chosen = 0;
        for (const auto& deck : collection.decks) {
            if (deck.id == collection.activeDeck) chosen = int(names.size());
            const auto count = std::count_if(deck.cards.begin(), deck.cards.end(), [](auto id) { return id != 0; });
            names.push_back(deck.name + (count < 5 ? "  (" + std::to_string(count) + "/5)" : ""));
        }
        if (names.empty()) names.push_back("Your deck");
        ImGui::SetCursorScreenPos(at);
        ImGui::BeginDisabled(!editable || collection.decks.size() < 2);
        if (select("##deck-pick", chosen, names, side - 48 * scale) && chosen < int(collection.decks.size()))
            request({{"action", "select"}, {"deckID", collection.decks[chosen].id}});
        ImGui::EndDisabled();
        if (button("new-deck", "+", at + ImVec2(side - 40 * scale, 0), ImVec2(40, 38) * scale, false,
                   editable && collection.decks.size() < collection.maxDecks)) {
            deckDialog = "new";
            std::snprintf(deckName, sizeof(deckName), "Deck %zu", collection.decks.size() + 1);
        }
        itemTooltip("New deck");
    }
    {
        const float each = (side - 16 * scale) / 3;
        const ImVec2 row = at + ImVec2(0, 46 * scale);
        if (button("rename", trc("deck.rename", "Rename"), row, ImVec2(each, 32 * scale), false,
                   editable && active != collection.decks.end()) &&
            !renamingDeck) {
            renamingDeck = true;
            focusDeckName = true;
            renamingDeckID = collection.activeDeck;
            std::snprintf(deckName, sizeof(deckName), "%s", active->name.c_str());
        }
        int n = 1;
        for (const auto& item : std::array<std::pair<const char*, const char*>, 2>{
                 {{"copy", trc("deck.copy", "Copy")}, {"delete", trc("deck.delete", "Delete")}}}) {
            const bool enabled =
                editable && (std::string_view(item.first) != "delete" || collection.decks.size() > 1) &&
                (std::string_view(item.first) != "copy" || collection.decks.size() < collection.maxDecks);
            if (button(item.first, item.second, row + ImVec2(n * (each + 8 * scale), 0), ImVec2(each, 32 * scale),
                       false, enabled)) {
                deckDialog = item.first;
                std::snprintf(deckName, sizeof(deckName), "%s",
                              active == collection.decks.end() ? "Deck" : active->name.c_str());
                if (deckDialog == "copy")
                    std::snprintf(deckName, sizeof(deckName), "Copy of %s",
                                  active == collection.decks.end() ? "Deck" : active->name.c_str());
            }
            ++n;
        }
    }
    // The five slots, in the order they are held.
    const float slotsTop = at.y + 92 * scale, strip = 40 * scale, profile = 198 * scale;
    const float rowH = std::clamp((at.y + size.y - slotsTop - strip - profile) / 5, 70 * scale, 128 * scale);
    int next = deckSlot;
    for (int i = 0; next < 0 && i < 5; ++i)
        if (!collection.deck[i]) next = i;
    for (int slot = 0; slot < 5; ++slot) {
        const ImVec2 pos(at.x, slotsTop + slot * rowH), extent(side, rowH - 6 * scale);
        const int index = collection.index(collection.deck[slot]);
        const bool foil = ttcg::isFoil(collection.deck[slot]);
        ImGui::PushID(slot);
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::InvisibleButton("slot", extent, ImGuiButtonFlags_EnableNav)) deckSlot = deckSlot == slot ? -1 : slot;
        const bool hover = ImGui::IsItemHovered(), focus = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
        if (index >= 0 && ((hover && ImGui::IsMouseDoubleClicked(0)) || inspectRequested()))
            inspectCard(index + (foil ? collection.cards.size() : 0), false);
        if (index >= 0 && editable && ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("TESSERA_SLOT", &slot, sizeof(slot));
            dragCard(index, foil);
            ImGui::EndDragDropSource();
        }
        bool receiving = false;
        if (ImGui::BeginDragDropTarget()) {
            receiving = true;
            if (const auto* payload = ImGui::AcceptDragDropPayload("TESSERA_CARD"))
                if (payload->DataSize == sizeof(ttcg::CardID)) {
                    const auto id = *static_cast<const ttcg::CardID*>(payload->Data);
                    if (collection.canUse(id, slot)) {
                        auto hand = collection.deck;
                        hand[slot] = id;
                        deckSlot = -1;
                        request({{"action", "deck"}, {"cards", hand}});
                    } else
                        collection.notice =
                            "That card cannot fill this slot. Check your owned copies and the deck limit.";
                }
            if (const auto* payload = ImGui::AcceptDragDropPayload("TESSERA_SLOT"))
                if (payload->DataSize == sizeof(int) && editable) {
                    const int source = *static_cast<const int*>(payload->Data);
                    if (source >= 0 && source < 5 && source != slot) {
                        auto hand = collection.deck;
                        std::swap(hand[source], hand[slot]);
                        deckSlot = slot;
                        request({{"action", "deck"}, {"cards", hand}});
                    }
                }
            ImGui::EndDragDropTarget();
        }
        const bool chosen = deckSlot == slot;
        if (chosen || hover || focus || receiving) {
            const ImU32 wash = (palette().selection & 0xffffff) | (chosen ? 0x90000000 : 0x48000000);
            d->AddRectFilledMultiColor(pos, pos + extent, wash, wash & 0xffffff, wash & 0xffffff, wash);
        }
        d->AddRectFilled(pos, pos + ImVec2(std::max(2.f, 2.5f * scale), extent.y),
                         chosen                         ? palette().accent
                         : slot == next && deckSlot < 0 ? palette().muted
                                                        : palette().line);
        const float ch = extent.y - 10 * scale, cw = ch * .75f;
        const ImVec2 art = pos + ImVec2(12 * scale, 5 * scale);
        const float textX = art.x + cw + 14 * scale, cross = 70 * scale, textW = pos.x + side - cross - textX;
        const std::string place = trFmt("deck.slotN", "Slot {slot}", {{"slot", std::to_string(slot + 1)}});
        if (index >= 0) {
            const auto& c = collection.cards[index];
            card(index, art, ImVec2(cw, ch), false, foil && face.foil, -1, 1 + slot);
            d->PushClipRect(ImVec2(textX, pos.y), ImVec2(textX + textW, pos.y + extent.y), true);
            const float block = 68 * scale, ty = pos.y + (extent.y - block) * .5f;
            text(ImVec2(textX, ty), fitted(c.name, 18, textW), 18, palette().ink);
            text(ImVec2(textX, ty + 27 * scale),
                 fitted(place + " · " + trFmt("card.tierN", "Tier {tier}", {{"tier", tierNumeral(c.tier)}}) +
                            (foil ? " · " + trs("card.foil", "Foil") : ""),
                        14, textW),
                 15, palette().muted);
            float ix = textX;
            for (int a = 0; a < 5; ++a)
                if (c.affinityMask & (1u << a)) {
                    const auto icon = assets.get("../icons/affinity-" + std::to_string(a) + ".png");
                    d->AddImage(icon.id, ImVec2(ix, ty + 49 * scale), ImVec2(ix + 17 * scale, ty + 66 * scale));
                    ix += 21 * scale;
                }
            std::string group;
            for (unsigned g = 0; g < ttcg::creatureGroups.size(); ++g)
                if (c.groups & (1ull << g))
                    group += (group.empty() ? "" : ", ") + std::string(locale.group(ttcg::creatureGroups[g]));
            text(ImVec2(ix + (ix > textX ? 4 * scale : 0), ty + 49 * scale), group, 15, palette().muted);
            d->PopClipRect();
            // The four ranks again, at a size that reads without leaning in.
            const ImVec2 centre(pos.x + side - cross * .5f - 2 * scale, pos.y + extent.y * .5f);
            const float reach = 19 * scale;
            const ImVec2 offsets[]{ImVec2(0, -reach), ImVec2(reach, 0), ImVec2(0, reach), ImVec2(-reach, 0)};
            for (int n = 0; n < 4; ++n) {
                const std::string rank = c.sides[n] == 10 ? "A" : std::to_string(c.sides[n]);
                const auto measure = font()->CalcTextSizeA(18 * scale, 1e5f, 0, rank.c_str());
                text(centre + offsets[n] - measure * .5f, rank, 18, palette().ink);
            }
        } else {
            d->AddRect(art, art + ImVec2(cw, ch), slot == next ? palette().muted : palette().line, 2 * scale);
            text(art + ImVec2(cw * .5f, ch * .5f - 15 * scale), "+", 26, palette().muted, 0, true);
            text(ImVec2(textX, pos.y + extent.y * .5f - 24 * scale),
                 collection.deck[slot] ? trs("deck.unavailable", "Unavailable") : trs("deck.empty", "Empty"), 18,
                 palette().muted);
            text(ImVec2(textX, pos.y + extent.y * .5f + 3 * scale), place, 15, palette().muted);
        }
        ImGui::PopID();
    }
    // One reserved strip: choosing a slot never moves the rest of the panel.
    const float y = slotsTop + 5 * rowH + 2 * scale;
    if (deckSlot >= 0) {
        text(ImVec2(at.x, y + 6 * scale), trFmt("deck.slotN", "Slot {slot}", {{"slot", std::to_string(deckSlot + 1)}}),
             15, palette().muted);
        const auto move = [&](const char* id, const char* label, float x, int to) {
            if (button(id, label, ImVec2(at.x + side - x * scale, y), ImVec2(38, 32) * scale, false,
                       editable && to >= 0 && to < 5)) {
                auto hand = collection.deck;
                std::swap(hand[deckSlot], hand[to]);
                deckSlot = to;
                request({{"action", "deck"}, {"cards", hand}});
            }
        };
        move("slot-left", "↑", 194, deckSlot - 1);
        itemTooltip(trs("deck.moveUp", "Move up"));
        move("slot-right", "↓", 150, deckSlot + 1);
        itemTooltip(trs("deck.moveDown", "Move down"));
        if (button("slot-remove", trc("deck.remove", "Remove"), ImVec2(at.x + side - 104 * scale, y),
                   ImVec2(104, 32) * scale, false, editable && collection.deck[deckSlot] != 0)) {
            auto hand = collection.deck;
            hand[deckSlot] = 0;
            soundCue("unslot");
            request({{"action", "deck"}, {"cards", hand}});
        }
    } else {
        const bool anyFilled =
            std::any_of(collection.deck.begin(), collection.deck.end(), [](auto id) { return id != 0; });
        const bool anyOwned = std::any_of(collection.cards.begin(), collection.cards.end(),
                                          [](const auto& c) { return c.owned[0] + c.owned[1] > 0; });
        const std::string prompt =
            next >= 0 ? trFmt("deck.fillSlot", "Fill slot {slot}", {{"slot", std::to_string(next + 1)}})
                      : trs("deck.selectSlot", "Select a slot to edit");
        text(ImVec2(at.x, y + 6 * scale), fitted(prompt, 15, side - 214 * scale), 15, palette().muted);
        if (button("deck-auto", trc("deck.auto", "Auto"), ImVec2(at.x + side - 208 * scale, y), ImVec2(66, 32) * scale,
                   false, editable && anyOwned))
            ImGui::OpenPopup("Auto-build deck");
        itemTooltip(trs("deck.autoTooltip", "Auto-build a 5-card deck from your collection"));
        if (button("deck-sort", trc("deck.sort", "Sort"), ImVec2(at.x + side - 136 * scale, y), ImVec2(64, 32) * scale,
                   false, editable && anyFilled)) {
            auto hand = collection.deck;
            std::stable_sort(hand.begin(), hand.end(), [&](auto a, auto b) {
                const int ia = collection.index(a), ib = collection.index(b);
                if ((ia < 0) != (ib < 0)) return ia >= 0;
                if (ia < 0) return false;
                return cardPower(collection.cards[ia]) > cardPower(collection.cards[ib]);
            });
            soundCue("slot");
            request({{"action", "deck"}, {"cards", hand}});
        }
        itemTooltip(trs("deck.sortTooltip", "Sort deck from highest to lowest power"));
        if (button("deck-clear", trc("deck.clear", "Clear"), ImVec2(at.x + side - 66 * scale, y),
                   ImVec2(66, 32) * scale, false, editable && anyFilled)) {
            soundCue("unslot");
            request({{"action", "deck"}, {"cards", ttcg::Hand{}}});
        }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12) * scale);
        if (ImGui::BeginPopup("Auto-build deck")) {
            struct Candidate {
                ttcg::CardID id;
                int index, power, reverseScore;
                bool legendary;
            };
            std::vector<Candidate> pool;
            for (int ci = 0; ci < int(collection.cards.size()); ++ci) {
                const auto& c = collection.cards[ci];
                const int limit = c.unique ? 1 : 2;
                int foilLeft = c.owned[1], stdLeft = c.owned[0];
                const int pwr = cardPower(c);
                int revScore = 0;
                for (int s = 0; s < 4; ++s) revScore += ttcg::sideRankCosts[ttcg::reversedRank(c.sides[s])];
                for (int copy = 0; copy < limit && foilLeft + stdLeft > 0; ++copy) {
                    const bool useFoil = foilLeft > 0;
                    if (useFoil)
                        --foilLeft;
                    else
                        --stdLeft;
                    pool.push_back(
                        {c.id | (useFoil ? ttcg::foilFlag : 0u), ci, pwr, revScore, c.rarity == "Legendary"});
                }
            }
            const auto applyHand = [&](const ttcg::Hand& hand) {
                deckSlot = -1;
                soundCue("slot");
                request({{"action", "deck"}, {"cards", hand}});
            };
            const auto buildCapped = [&](int maxPower, int maxLegs) -> ttcg::Hand {
                auto sorted = pool;
                std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
                    return a.power != b.power ? a.power > b.power : a.id < b.id;
                });
                // Keep top candidates across power bands so exact search stays instantaneous.
                std::vector<Candidate> slim;
                std::array<int, 301> bucket{};
                for (const auto& cand : sorted) {
                    const int b = std::clamp(cand.power, 0, 300);
                    if (bucket[b] < 5 && slim.size() < 40) {
                        ++bucket[b];
                        slim.push_back(cand);
                    }
                }
                // Always include lowest-power cards so a legal budget fit is found if one exists.
                for (auto it = sorted.rbegin(); it != sorted.rend() && slim.size() < 50; ++it) {
                    if (std::none_of(slim.begin(), slim.end(),
                                     [&](const auto& x) { return x.index == it->index && x.id == it->id; }))
                        slim.push_back(*it);
                }
                std::stable_sort(slim.begin(), slim.end(),
                                 [](const auto& a, const auto& b) { return a.power > b.power; });
                ttcg::Hand best{};
                int bestPower = -1;
                const int n = int(slim.size());
                std::array<int, 5> cur{};
                auto dfs = [&](auto&& self, int start, int depth, int sumP, int sumL) -> void {
                    if (sumP > maxPower || sumL > maxLegs) return;
                    if (depth == 5) {
                        if (sumP > bestPower) {
                            bestPower = sumP;
                            for (int k = 0; k < 5; ++k) best[k] = slim[cur[k]].id;
                        }
                        return;
                    }
                    const int need = 5 - depth;
                    if (start + need > n) return;
                    int upper = sumP;
                    for (int k = 0; k < need; ++k) upper += slim[start + k].power;
                    if (upper <= bestPower) return;
                    for (int i = start; i <= n - need; ++i) {
                        cur[depth] = i;
                        self(self, i + 1, depth + 1, sumP + slim[i].power, sumL + (slim[i].legendary ? 1 : 0));
                    }
                };
                if (n >= 5) dfs(dfs, 0, 0, 0, 0);
                if (bestPower < 0) {
                    // Fewer than 5 cards fit the cap: take the lowest-power owned cards.
                    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
                        return a.legendary != b.legendary ? !a.legendary : a.power < b.power;
                    });
                    for (int k = 0; k < 5 && k < int(sorted.size()); ++k) best[k] = sorted[k].id;
                }
                return best;
            };
            const auto buildTopBy = [&](auto scoreFn) -> ttcg::Hand {
                auto sorted = pool;
                std::stable_sort(sorted.begin(), sorted.end(), [&](const auto& a, const auto& b) {
                    const int sa = scoreFn(a), sb = scoreFn(b);
                    return sa != sb ? sa > sb : a.power > b.power;
                });
                ttcg::Hand out{};
                for (int k = 0; k < 5 && k < int(sorted.size()); ++k) out[k] = sorted[k].id;
                return out;
            };
            if (ImGui::Selectable((trs("deck.auto.maxPower", "Max Power") + "###auto-max").c_str()))
                applyHand(buildTopBy([](const Candidate& c) { return c.power; }));
            const auto c0 = ttcg::tournamentDeckCap(0), c1 = ttcg::tournamentDeckCap(1),
                       c2 = ttcg::tournamentDeckCap(2);
            if (ImGui::Selectable(
                    (trFmt("deck.auto.regular", "Regular (max {cap})", {{"cap", std::to_string(c0.power)}}) +
                     "###auto-reg")
                        .c_str()))
                applyHand(buildCapped(c0.power, c0.legendaries));
            if (ImGui::Selectable(
                    (trFmt("deck.auto.invitational", "Invitational (max {cap})", {{"cap", std::to_string(c1.power)}}) +
                     "###auto-inv")
                        .c_str()))
                applyHand(buildCapped(c1.power, c1.legendaries));
            if (ImGui::Selectable(
                    (trFmt("deck.auto.masters", "Masters (max {cap})", {{"cap", std::to_string(c2.power)}}) +
                     "###auto-mst")
                        .c_str()))
                applyHand(buildCapped(c2.power, c2.legendaries));
            if (ImGui::Selectable((trs("deck.auto.reverse", "Reverse (low ranks)") + "###auto-rev").c_str()))
                applyHand(buildTopBy([](const Candidate& c) { return c.reverseScore; }));
            if (ImGui::Selectable((trs("deck.auto.group", "Best group synergy") + "###auto-grp").c_str())) {
                int bestG = -1, bestScore = -1;
                for (unsigned g = 0; g < ttcg::creatureGroups.size(); ++g) {
                    int count = 0, pwrSum = 0;
                    auto sorted = pool;
                    std::stable_sort(sorted.begin(), sorted.end(),
                                     [](const auto& a, const auto& b) { return a.power > b.power; });
                    for (const auto& c : sorted)
                        if ((collection.cards[c.index].groups & (1ull << g)) && count < 5) {
                            ++count;
                            pwrSum += c.power;
                        }
                    const int score = count * 1000 + pwrSum;
                    if (count > 0 && score > bestScore) {
                        bestScore = score;
                        bestG = int(g);
                    }
                }
                applyHand(buildTopBy([&](const Candidate& c) {
                    return (bestG >= 0 && (collection.cards[c.index].groups & (1ull << bestG)) ? 10000 : 0) + c.power;
                }));
            }
            if (ImGui::Selectable((trs("deck.auto.affinity", "Best affinity synergy") + "###auto-aff").c_str())) {
                int bestA = -1, bestScore = -1;
                for (int a = 0; a < 5; ++a) {
                    int count = 0, pwrSum = 0;
                    auto sorted = pool;
                    std::stable_sort(sorted.begin(), sorted.end(),
                                     [](const auto& a, const auto& b) { return a.power > b.power; });
                    for (const auto& c : sorted)
                        if ((collection.cards[c.index].affinityMask & (1u << a)) && count < 5) {
                            ++count;
                            pwrSum += c.power;
                        }
                    const int score = count * 1000 + pwrSum;
                    if (count > 0 && score > bestScore) {
                        bestScore = score;
                        bestA = a;
                    }
                }
                applyHand(buildTopBy([&](const Candidate& c) {
                    return (bestA >= 0 && (collection.cards[c.index].affinityMask & (1u << bestA)) ? 10000 : 0) +
                           c.power;
                }));
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    }
    // What the deck adds up to.
    std::array<int, ttcg::creatureGroups.size()> groups{};
    std::array<int, 5> affinities{};
    std::array<int, 4> totals{};
    int held = 0, totalPower = 0, legendaries = 0;
    for (auto id : collection.deck) {
        const auto i = collection.index(id);
        if (i < 0) continue;
        const auto& c = collection.cards[i];
        ++held;
        totalPower += cardPower(c);
        legendaries += c.rarity == "Legendary";
        for (int n = 0; n < 4; ++n) totals[n] += c.sides[n];
        for (unsigned g = 0; g < groups.size(); ++g)
            if (c.groups & (1ull << g)) ++groups[g];
        for (int a = 0; a < 5; ++a)
            if (c.affinityMask & (1u << a)) ++affinities[a];
    }
    const ImVec2 summary(at.x, y + strip + 4 * scale);
    skinRule(summary, summary + ImVec2(side, 0), .5f);
    const auto cap0 = ttcg::tournamentDeckCap(0), cap1 = ttcg::tournamentDeckCap(1), cap2 = ttcg::tournamentDeckCap(2);
    const ImU32 powerTone = totalPower > cap2.power || legendaries > cap2.legendaries     ? lossInk()
                            : totalPower <= cap0.power && legendaries <= cap0.legendaries ? gainInk()
                                                                                          : palette().accent;
    {
        const ImVec2 plate(summary.x, summary.y + 8 * scale);
        const ImVec2 plateEnd(plate.x + side, plate.y + 60 * scale);
        const ImU32 edge = held ? powerTone : palette().line;
        d->AddRectFilled(plate, plateEnd, fade(held ? powerTone : palette().selection, held ? .13f : .07f), 4 * scale);
        d->AddRect(plate, plateEnd, fade(edge, held ? .70f : .45f), 4 * scale, 0, std::max(1.f, scale));
        d->AddRectFilled(plate, ImVec2(plate.x + std::max(3.f, 3.5f * scale), plateEnd.y), edge, 2 * scale);
        text(plate + ImVec2(12 * scale, 5 * scale),
             trFmt("deck.power", "Deck Power {power}", {{"power", std::to_string(totalPower)}}), 21,
             held ? powerTone : palette().muted);
        if (held) {
            const std::string legLabel =
                trFmt("deck.legShort", "{count} Leg.", {{"count", std::to_string(legendaries)}});
            textRight(ImVec2(plateEnd.x - 10 * scale, plate.y + 8 * scale), legLabel, 15,
                      legendaries > cap2.legendaries ? lossInk()
                      : legendaries                  ? palette().accent
                                                     : palette().muted);
        }
        struct TierBadge {
            const char* name;
            ttcg::TournamentDeckCap cap;
        };
        const std::array<TierBadge, 3> tiers{{{trc("circuit.short.regular", "Reg"), cap0},
                                              {trc("circuit.short.invitational", "Inv"), cap1},
                                              {trc("circuit.short.masters", "Mst"), cap2}}};
        const float chipGap = 6 * scale, chipW = (side - 20 * scale - 2 * chipGap) / 3.f, chipH = 21 * scale;
        for (int t = 0; t < 3; ++t) {
            const bool ok = totalPower <= tiers[t].cap.power && legendaries <= tiers[t].cap.legendaries;
            const ImVec2 cp(plate.x + 10 * scale + t * (chipW + chipGap), plate.y + 33 * scale);
            const ImU32 tone = held ? (ok ? gainInk() : lossInk()) : palette().muted;
            d->AddRectFilled(cp, cp + ImVec2(chipW, chipH), fade(tone, held ? (ok ? .18f : .11f) : .06f), 3 * scale);
            d->AddRect(cp, cp + ImVec2(chipW, chipH), fade(tone, held ? (ok ? .75f : .42f) : .28f), 3 * scale, 0,
                       std::max(1.f, scale));
            const std::string tag = std::string(tiers[t].name) + " " + std::to_string(tiers[t].cap.power);
            text(cp + ImVec2(chipW * .5f, 2 * scale), tag, 15, tone, 0, true);
        }
    }
    const float statsTop = summary.y + 74 * scale;
    textCaps(ImVec2(summary.x, statsTop + 4 * scale), trs("deck.averageRanks", "Average ranks"), 12.5f, palette().muted,
             1.2f);
    {
        const ImVec2 centre(summary.x + 52 * scale, statsTop + 74 * scale);
        const float reach = 28 * scale;
        const ImVec2 offsets[]{ImVec2(0, -reach), ImVec2(reach, 0), ImVec2(0, reach), ImVec2(-reach, 0)};
        const ImVec2 diamond[]{centre + ImVec2(0, -9 * scale), centre + ImVec2(9 * scale, 0),
                               centre + ImVec2(0, 9 * scale), centre + ImVec2(-9 * scale, 0)};
        d->AddPolyline(diamond, 4, palette().line, ImDrawFlags_Closed, std::max(1.f, scale));
        for (int n = 0; n < 4; ++n) {
            char value[16];
            std::snprintf(value, sizeof(value), held ? "%.1f" : "–", held ? totals[n] / float(held) : 0.f);
            const auto measure = font()->CalcTextSizeA(18 * scale, 1e5f, 0, value);
            text(centre + offsets[n] - measure * .5f, value, 18, held ? palette().ink : palette().muted);
        }
    }
    const float factsX = summary.x + 118 * scale, factsW = side - 118 * scale;
    float ax = factsX;
    for (int a = 0; a < 5; ++a)
        if (affinities[a]) {
            const ImVec2 pos(ax, statsTop + 28 * scale);
            ImGui::SetCursorScreenPos(pos);
            ImGui::InvisibleButton(("deck-affinity-" + std::to_string(a)).c_str(), ImVec2(35, 22) * scale);
            itemTooltip(std::string(locale.affinity(ttcg::attributeNames[a])) + ": " + std::to_string(affinities[a]));
            auto icon = assets.get("../icons/affinity-" + std::to_string(a) + ".png");
            d->AddImage(icon.id, pos, pos + ImVec2(20, 20) * scale);
            text(pos + ImVec2(23, 2) * scale, std::to_string(affinities[a]), 15, palette().muted);
            ax += 39 * scale;
        }
    std::string groupSummary;
    for (unsigned g = 0; g < groups.size(); ++g)
        if (groups[g])
            groupSummary += (groupSummary.empty() ? "" : " · ") + std::string(locale.group(ttcg::creatureGroups[g])) +
                            " " + std::to_string(groups[g]);
    d->PushClipRect(ImVec2(factsX, statsTop), ImVec2(factsX + factsW, at.y + size.y), true);
    text(ImVec2(factsX, statsTop + (ax > factsX ? 58 : 28) * scale), groupSummary, 15, palette().muted, factsW);
    d->PopClipRect();
    pickerFilters(mid, width);
    const auto grid = mid + ImVec2(0, 86 * scale);
    cardGrid(grid, ImVec2(width, at.y + size.y - grid.y));
    divider(at.x + size.x - right - gap * .5f);
    drawDetail(at + ImVec2(size.x - right, 0), ImVec2(right, size.y));
}
void App::pickerFilters(ImVec2 at, float width) {
    ImGui::SetCursorScreenPos(at);
    ImGui::SetNextItemWidth(width);
    if (ImGui::InputTextWithHint("##deck-search", "Search cards", query, sizeof(query))) refreshFilter();
}
void App::deckModal() {
    if (!deckDialog.empty() && !ImGui::IsPopupOpen("Deck")) ImGui::OpenPopup("Deck");
    ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * .5f, ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(470, 210) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 24) * scale);
    if (ImGui::BeginPopupModal("Deck", nullptr,
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | popupFlags())) {
        popupSurface();
        const bool remove = deckDialog == "delete";
        std::string name = "this deck";
        for (const auto& deck : collection.decks)
            if (deck.id == collection.activeDeck) name = deck.name;
        const float room = 422 * scale;
        const auto say = [&](const std::string& value, float pixels, ImU32 colour) {
            const auto at = ImGui::GetCursorScreenPos();
            text(at, value, pixels, colour, room);
            ImGui::Dummy(ImVec2(room, font()->CalcTextSizeA(pixels * scale, 1e5f, room, value.c_str()).y));
        };
        say(remove                 ? "Delete " + name + "?"
            : deckDialog == "new"  ? "New deck"
            : deckDialog == "copy" ? "Copy " + name
                                   : "Rename " + name,
            21, palette().accent);
        ImGui::Dummy(ImVec2(1, 12 * scale));
        bool enter = false;
        if (remove)
            say("Your cards stay in the album.", 18, palette().ink);
        else {
            ImGui::SetNextItemWidth(-1);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            enter = ImGui::InputText("##deck-name", deckName, sizeof(deckName), ImGuiInputTextFlags_EnterReturnsTrue);
        }
        ImGui::Dummy(ImVec2(1, 12 * scale));
        const auto pos = ImGui::GetCursorScreenPos();
        if (button("cancel", "Cancel", pos, ImVec2(180, 39) * scale) || backPressed()) {
            deckDialog.clear();
            ImGui::CloseCurrentPopup();
        } else if (button("save-deck", remove ? "Delete" : "Save", pos + ImVec2(215, 0) * scale,
                          ImVec2(180, 39) * scale, true,
                          !collection.busy && (remove || ttcg::validDeckName(deckName))) ||
                   enter) {
            if (remove || ttcg::validDeckName(deckName)) {
                request({{"action", deckDialog}, {"name", deckName}});
                deckDialog.clear();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
}
