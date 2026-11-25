#include "GameApp.h"
#include <bit>
#include "Announcements.h"
namespace preview {
void GameApp::tournaments(ImVec2 at, ImVec2 size) {
    const auto& c = member(state, "collection");
    const auto& data = member(c, "tournaments");
    const auto& all = arrayMember(data, "events");
    const float nav = AlbumLayout::navigation * scale, gap = AlbumLayout::gap * scale;
    line(at + ImVec2(nav + gap / 2, 0), at + ImVec2(nav + gap / 2, size.y));
    if (button("available", trc("tournament.available", "Available"), at, ImVec2(103, 35) * scale, !history)) {
        history = false;
        eventID = 0;
    }
    if (button("history", trc("tournament.history", "History"), at + ImVec2(111, 0) * scale, ImVec2(85, 35) * scale,
               history)) {
        history = true;
        eventID = 0;
    }
    std::vector<const Json*> events;
    for (const auto& e : all)
        if (history ? flag(e, "joined") && number(e, "champion") != 0
                    : !number(e, "champion") && number(data, "hour") < number(e, "ends"))
            events.push_back(&e);
    const auto priority = [&](const Json* e) {
        return flag(*e, "joined") && !flag(*e, "eliminated")       ? 0
               : flag(*e, "canEnter")                              ? 1
               : number(*e, "hold") == number(data, "currentHold") ? 2
                                                                   : 3;
    };
    std::sort(events.begin(), events.end(), [&](const auto* a, const auto* b) {
        if (history) return number(*a, "ends") > number(*b, "ends");
        if (priority(a) != priority(b)) return priority(a) < priority(b);
        return number(*a, "ends") < number(*b, "ends");
    });
    if (std::none_of(events.begin(), events.end(), [&](const auto* e) { return number(*e, "id") == int(eventID); }))
        eventID = events.empty() ? 0 : number(*events.front(), "id");
    ImGui::SetCursorScreenPos(at + ImVec2(0, 54) * scale);
    ImGui::BeginChild("tournament-list", ImVec2(nav, size.y - 54 * scale), ImGuiChildFlags_NavFlattened);
    for (auto* e : events) {
        const int id = number(*e, "id");
        const bool won = number(*e, "champion") == 20;
        const bool unseen = flag(*e, "unseen") && !seenEvents.contains(id);
        if (chapter("event" + std::to_string(id), label(*e, "name"), ImGui::GetCursorScreenPos(),
                    ImVec2(nav - 20 * scale, 75 * scale), id == int(eventID), label(*e, "circuitName"), 0,
                    won      ? 1
                    : unseen ? 2
                             : 0))
            eventID = id;
        ImGui::Dummy(ImVec2(0, 4 * scale));
    }
    ImGui::EndChild();
    const auto origin = at + ImVec2(nav + gap, 0);
    const float width = size.x - nav - gap;
    const auto* current = tournament(eventID);
    if (!current) {
        text(origin,
             history ? trs("tournament.noHistory", "No tournament history")
                     : trs("tournament.findAtInn", "Speak with an innkeeper to find and enter tournaments."),
             21, palette().muted, width);
        return;
    }
    const auto& e = *current;
    if (flag(e, "unseen") && !seenEvents.contains(eventID)) {
        seenEvents.insert(eventID);
        send("tournament", "seen " + std::to_string(eventID), false);
    }
    text(origin, label(e, "name") + " · " + std::string(locale.circuit(label(e, "circuitName"))), 32, palette().accent,
         width - 170 * scale);
    const auto champion = number(e, "champion");
    text(origin + ImVec2(width - 170 * scale, 14 * scale),
         champion                ? (champion == 20          ? trs("tournament.status.champion", "Champion")
                                    : flag(e, "eliminated") ? trs("tournament.status.eliminated", "Eliminated")
                                                            : trs("tournament.status.complete", "Complete"))
         : flag(e, "eliminated") ? trs("tournament.status.withdrawn", "Withdrawn")
         : flag(e, "joined")     ? trs("tournament.status.inProgress", "In progress")
                                 : trs("tournament.status.open", "Open for entry"),
         18, palette().accent, 170 * scale);
    text(origin + ImVec2(0, 44) * scale, label(e, "venue") + " · " + label(e, "host"), 18, palette().muted);
    line(origin + ImVec2(0, 82) * scale, origin + ImVec2(width, 82 * scale));
    ruleChips(origin + ImVec2(0, 91) * scale, width, number(e, "rules"), -1, false, true);
    text(origin + ImVec2(0, 135) * scale,
         champion ? trFmt("tournament.endedAt", "Ended {date}", {{"date", label(e, "endsLabel")}})
                  : trFmt("tournament.closesAt", "Closes {date}", {{"date", label(e, "endsLabel")}}),
         15, palette().muted);
    const float prizes = 205 * scale, boardW = width - prizes - gap, top = 185 * scale,
                availableH = size.y - top - 90 * scale, colGap = 15 * scale, colW = (boardW - 2 * colGap) / 3;
    for (int col = 0; col < 3; ++col) {
        const char* title = col == 0   ? trc("tournament.round.quarterfinals", "Quarterfinals")
                            : col == 1 ? trc("tournament.round.semifinals", "Semifinals")
                                       : trc("tournament.round.final", "Final");
        text(origin + ImVec2(col * (colW + colGap), top - 20 * scale), title, 18, palette().muted);
        const int start = col == 0 ? 8 : col == 1 ? 12 : 14, count = col == 0 ? 4 : col == 1 ? 2 : 1;
        const float section = availableH / count, pairH = std::min(86 * scale, section - 12 * scale);
        for (int pair = 0; pair < count; ++pair) {
            const int node = start + pair;
            const auto pos = origin + ImVec2(col * (colW + colGap), top + (pair + .5f) * section - pairH / 2);
            auto* d = ImGui::GetWindowDrawList();
            d->AddRectFilled(pos, pos + ImVec2(colW, pairH), IM_COL32(0, 0, 0, 40));
            d->AddRect(pos, pos + ImVec2(colW, pairH), palette().line);
            if (col < 2) {
                // The winner's path to the next round.
                const float next = availableH / (count / 2);
                const ImVec2 from = pos + ImVec2(colW, pairH / 2),
                             to = origin + ImVec2((col + 1) * (colW + colGap), top + (pair / 2 + .5f) * next);
                const ImVec2 path[]{from, ImVec2(from.x + colGap * .5f, from.y), ImVec2(from.x + colGap * .5f, to.y),
                                    to};
                d->AddPolyline(path, 4, fade(palette().muted, .6f), 0, std::max(1.f, scale));
            }
            line(pos + ImVec2(0, pairH / 2), pos + ImVec2(colW, pairH / 2));
            for (int side = 0; side < 2; ++side) {
                const int slot = (node - 8) * 2 + side;
                const auto& bracket = member(e, "bracket");
                if (!bracket.is_array() || slot >= int(bracket.size())) continue;
                const auto& player = bracket[slot];
                const int wins = itemNumber(member(e, "wins")[node - 8], side, 0);
                const auto row = pos + ImVec2(0, side * pairH / 2);
                if (number(player, "id") == 20)
                    d->AddRectFilled(row, row + ImVec2(colW, pairH / 2), (palette().selection & 0xffffff) | 0x55000000);
                text(row + ImVec2(10, 10) * scale, flag(player, "reserved") ? "Open" : label(player, "name"), 15,
                     wins == 2 ? palette().accent : palette().ink, colW - 40 * scale);
                if (number(player, "id"))
                    text(row + ImVec2(colW - 24 * scale, 10 * scale), std::to_string(wins), 18, palette().muted);
            }
        }
    }
    const auto prizeAt = origin + ImVec2(width - prizes, top);
    line(prizeAt - ImVec2(gap / 2, 15 * scale), prizeAt + ImVec2(-gap / 2, availableH));
    textCaps(prizeAt, trs("tournament.prize", "Prize"), 13.5f, palette().muted, 1.6f);
    text(prizeAt + ImVec2(0, 26) * scale,
         trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(number(e, "purse"))}}), 26,
         skin().value);
    text(prizeAt + ImVec2(0, 62) * scale, label(e, "prize"), 18, palette().ink, prizes);
    if (arrayMember(e, "prizeCards").empty())
        if (const auto pack = assets.pack(1); pack.id) {
            // The pack itself, so the prize is something to look at.
            const float h = std::min(190 * scale, availableH - 190 * scale), w = h * pack.width / pack.height;
            if (h > 60 * scale)
                ImGui::GetWindowDrawList()->AddImage(pack.id, prizeAt + ImVec2((prizes - w) * .5f, 112 * scale),
                                                     prizeAt + ImVec2((prizes + w) * .5f, 112 * scale + h));
        }
    int pindex = 0;
    const auto& prizesList = arrayMember(e, "prizeCards");
    for (const auto& id : prizesList) {
        const float cardW = prizesList.size() > 1 ? (prizes - 10 * scale) / 2 : prizes;
        const auto pos = prizeAt + ImVec2((pindex % 2) * (cardW + 10 * scale),
                                          103 * scale + (pindex / 2) * (cardW / .75f + 15 * scale));
        const ImVec2 extent(cardW, cardW / .75f);
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::InvisibleButton(("prize" + std::to_string(pindex)).c_str(), extent, ImGuiButtonFlags_EnableNav))
            inspectCard(id.get<int>());
        displayCard(id.get<int>(), pos, extent, false, -1, MaterialSlot::eventPrizes + pindex);
        ++pindex;
    }
    if (number(e, "fee") && !flag(e, "joined"))
        text(prizeAt + ImVec2(0, availableH - 20 * scale),
             trFmt("tournament.entryFee", "Entry: {amount} gold", {{"amount", std::to_string(number(e, "fee"))}}), 15,
             palette().muted);
    const auto footer = origin + ImVec2(0, size.y - 63 * scale);
    line(footer, footer + ImVec2(width, 0));
    if (champion) return;
    const bool joined = flag(e, "joined"), play = joined && !flag(e, "eliminated"), registration = !joined;
    const auto& interrupted = member(state, "interruptedMatch");
    const bool hasInterrupted = !interrupted.is_null() && !interrupted.empty(),
               same = hasInterrupted && number(interrupted, "tournament") == int(eventID);
    std::string reason;
    int playable = 0;
    for (const auto& card : collection.cards) playable += std::min(card.unique ? 1 : 2, card.owned[0] + card.owned[1]);
    if (!flag(member(state, "settings"), "gamesEnabled", true))
        reason = trs("tournament.reason.gamesDisabled", "Turn on Tessera games in Settings to play.");
    else if (hasInterrupted)
        reason = same ? flag(interrupted, "canResume")
                            ? ""
                            : trFmt("tournament.reason.returnToResume", "Return to {venue} to resume.",
                                    {{"venue", label(e, "venue")}})
                      : trs("tournament.reason.finishInterrupted", "Finish your interrupted game first.");
    else if (registration && flag(data, "activeEntry"))
        reason = trs("tournament.reason.finishCurrent", "Finish your current tournament first.");
    else if (registration && !flag(e, "canEnter"))
        reason = trFmt("tournament.reason.speakToHost", "Speak to {host} at {venue} to enter.",
                       {{"host", label(e, "host")}, {"venue", label(e, "venue")}});
    else if (!flag(e, "atVenue"))
        reason = trFmt("tournament.reason.returnToPlay", "Return to {venue} to play.", {{"venue", label(e, "venue")}});
    else if (registration && number(c, "gold") < number(e, "fee"))
        reason = trs("tournament.reason.notEnoughGold", "Not enough gold for entry.");
    else if (registration && playable < 5)
        reason = trs("tournament.reason.needFiveCards", "You need five playable cards to enter.");
    text(footer + ImVec2(0, play && !hasInterrupted ? -28 : 23) * scale, reason, 15, palette().muted,
         width - 250 * scale);
    if (play && !hasInterrupted) {
        if (button("tournament-deck", trc("lobby.editDeck", "Edit deck"), footer + ImVec2(0, 20) * scale,
                   ImVec2(110, 36) * scale)) {
            tab = 1;
            screen = 3;
        }
        if (button("withdraw", trc("tournament.withdraw", "Withdraw"), footer + ImVec2(120, 20) * scale,
                   ImVec2(110, 36) * scale))
            confirm(trs("confirm.withdraw.title", "Withdraw from tournament?"),
                    number(e, "fee") ? trs("confirm.withdraw.noRefund", "Your entry fee will not be refunded.")
                                     : trs("confirm.leaveGame.tournament", "This ends your tournament run."),
                    "tournament", "withdraw " + std::to_string(eventID), trs("tournament.withdraw", "Withdraw"));
    }
    if (registration || play || same) {
        const char* action = same ? flag(interrupted, "finished") ? trc("tournament.collectRewards", "Collect rewards")
                                                                  : trc("tournament.resumeGame", "Resume game")
                             : registration            ? trc("tournament.enter", "Enter tournament")
                             : number(e, "round") == 1 ? trc("tournament.playQuarterfinal", "Play quarterfinal")
                             : number(e, "round") == 2 ? trc("tournament.playSemifinal", "Play semifinal")
                                                       : trc("tournament.playFinal", "Play final");
        if (button("tournament-action", action, footer + ImVec2(width - 215 * scale, 17 * scale),
                   ImVec2(215, 40) * scale, true, reason.empty() && !pendingCommand)) {
            if (same)
                send("interrupted", "resume");
            else if (registration)
                confirm(number(e, "fee") ? trFmt("confirm.enterFee", "Enter for {amount} gold?",
                                                 {{"amount", std::to_string(number(e, "fee"))}})
                                         : trs("confirm.enterFree", "Enter tournament?"),
                        "", "tournament", "enter " + std::to_string(eventID), trs("tournament.enterBtn", "Enter"));
            else
                send("tournament", "round " + std::to_string(eventID));
        }
    }
}
void GameApp::tournamentOutcome() {
    if (!sourceReady || flag(state, "settling") || !member(state, "interruptedMatch").is_null()) return;
    const auto& c = member(state, "collection");
    const Json* current = nullptr;
    if (label(state, "phase") == "result") current = tournament(number(c, "tournamentID"));
    if (!current)
        for (const auto& e : arrayMember(member(c, "tournaments"), "events"))
            if (number(e, "announcement")) {
                current = &e;
                break;
            }
    if (!current || inspecting || showRuleReference || !confirmationTitle.empty()) return;
    const auto& e = *current;
    eventID = number(e, "id");
    if (!ImGui::IsPopupOpen("Tournament result")) ImGui::OpenPopup("Tournament result");
    const float width = 850 * scale;
    // Only prize cards and foil upgrades need the tall dialog.
    const bool tall = !arrayMember(e, "prizeCards").empty() || number(e, "foilUpgrades");
    ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * .5f, ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(
        ImVec2(width, std::min((tall ? 775 : 400) * scale, ImGui::GetIO().DisplaySize.y - 45 * scale)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30, 28) * scale);
    if (ImGui::BeginPopupModal("Tournament result", nullptr, ImGuiWindowFlags_NoDecoration | popupFlags())) {
        popupSurface();
        const bool champion = number(e, "champion") == 20, over = number(e, "champion") || flag(e, "eliminated");
        const int announce = number(e, "announcement"), upgrades = number(e, "foilUpgrades");
        const auto outcome = itemNumber(member(state, "score"), 0) == itemNumber(member(state, "score"), 1) ? "Draw"
                             : itemNumber(member(state, "score"), 0) > 5 ? "Game won"
                                                                         : "Game lost";
        const auto title = champion                ? "Tournament won"
                           : announce == 1         ? "Through to the semifinals"
                           : announce == 2         ? "Through to the final"
                           : flag(e, "eliminated") ? "Tournament over"
                                                   : outcome;
        // A centred heading in the outcome's own colour, between two rules.
        const bool lost = flag(e, "eliminated") || std::string_view(title) == "Game lost";
        const ImU32 tone = champion ? goldInk() : lost ? skin().notice : skin().value;
        const float middle = ImGui::GetWindowPos().x + width * .5f;
        const auto centred = [&](const std::string& value, float pixels, ImU32 colour, float gap) {
            const auto at = ImGui::GetCursorScreenPos();
            text(ImVec2(middle, at.y), value, pixels, colour, 0, true);
            ImGui::Dummy(ImVec2(1, (pixels * 1.3f + gap) * scale));
        };
        {
            const auto at = ImGui::GetCursorScreenPos();
            const float half = capsWidth(title, 30, 4) * .5f + 26 * scale, y = at.y + 22 * scale;
            textCaps(ImVec2(middle, at.y + 2 * scale), title, 30, tone, 4, true);
            const float reach = std::max(0.f, width * .5f - 40 * scale - half);
            gradientLine(ImGui::GetWindowDrawList(), ImVec2(middle - half - reach, y), reach, fade(tone, .7f));
            gradientLine(ImGui::GetWindowDrawList(), ImVec2(middle + half, y), reach, fade(tone, .7f));
            ImGui::Dummy(ImVec2(1, 56 * scale));
        }
        centred(label(e, "name") + " · " + label(e, "circuitName"), 21, palette().muted, 4);
        const int node = number(e, "lastNode", 8);
        if (node >= 8 && node <= 14) {
            const auto& wins = member(e, "wins")[node - 8];
            centred(std::string(node < 12   ? "Quarterfinals"
                                : node < 14 ? "Semifinals"
                                            : "Final") +
                        " · " + std::to_string(itemNumber(wins, 0, 0)) + "–" + std::to_string(itemNumber(wins, 1, 0)),
                    21, palette().muted, 4);
        }
        ImGui::Dummy(ImVec2(0, 16 * scale));
        if (champion) {
            centred(std::to_string(number(e, "purse")) + " gold", 26, skin().value, 6);
            if (!upgrades) centred(label(e, "prize"), 21, palette().ink, 4);
            const auto p = ImGui::GetCursorScreenPos() + ImVec2(0, 15 * scale);
            int slot = 0;
            const auto& cards = arrayMember(e, "prizeCards");
            for (const auto& id : cards) {
                const auto pos = p + ImVec2(slot * 198 * scale, 0);
                ImGui::SetCursorScreenPos(pos);
                if (ImGui::InvisibleButton(("reward-art" + std::to_string(slot)).c_str(), ImVec2(180, 240) * scale,
                                           ImGuiButtonFlags_EnableNav))
                    inspectCard(id.get<int>());
                displayCard(id.get<int>(), pos, ImVec2(180, 240) * scale, false, -1, MaterialSlot::resultPrizes + slot);
                ++slot;
            }
            if (!cards.empty()) {
                ImGui::SetCursorScreenPos(p + ImVec2(0, 256) * scale);
                ImGui::Dummy(ImVec2(1, 1));
            }
        }
        if (upgrades) {
            textBlock(std::to_string(upgrades) + " foil upgrade" + (upgrades == 1 ? "" : "s") + " remaining",
                      width - 60 * scale, 21, palette().accent);
            std::vector<int> options;
            for (int i = 0; i < int(collection.cards.size()); ++i)
                if (collection.cards[i].owned[0] > 0 && collection.cards[i].owned[1] < 1000000) options.push_back(i);
            std::sort(options.begin(), options.end(),
                      [&](int a, int b) { return collection.cards[a].name < collection.cards[b].name; });
            if (std::find(options.begin(), options.end(), int(foilSelection)) == options.end())
                foilSelection = options.empty() ? 0 : options.front();
            std::vector<std::string> names;
            int selected = 0;
            for (int id : options) {
                if (id == int(foilSelection)) selected = int(names.size());
                names.push_back(collection.cards[id].name);
            }
            if (names.empty())
                textBlock("No cards to upgrade", 500 * scale, 18, palette().muted);
            else {
                // A grid to pick from, as in the album: a long dropdown can't be worked with a pad.
                const auto p = ImGui::GetCursorScreenPos();
                const float side = 230 * scale, gridWidth = width - 60 * scale - side - 20 * scale,
                            gridHeight = 380 * scale;
                ImGui::SetNextItemWidth(gridWidth);
                ImGui::InputTextWithHint("##foil-search", "Find a card", foilQuery, sizeof(foilQuery));
                std::vector<int> shown;
                for (int id : options)
                    if (!foilQuery[0] || lower(collection.cards[id].name).find(lower(foilQuery)) != std::string::npos)
                        shown.push_back(id);
                ImGui::SetCursorScreenPos(p + ImVec2(0, 46 * scale));
                ImGui::BeginChild("foil-cards", ImVec2(gridWidth, gridHeight - 46 * scale),
                                  ImGuiChildFlags_NavFlattened);
                const float gap = 8 * scale, tile = 86 * scale, tileHeight = tile / .75f;
                const int columns = std::max(1, int((gridWidth - 14 * scale + gap) / (tile + gap)));
                ImGuiListClipper clip;
                clip.Begin((int(shown.size()) + columns - 1) / columns, tileHeight + gap);
                while (clip.Step())
                    for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
                        const auto at = ImGui::GetCursorScreenPos();
                        for (int col = 0; col < columns && row * columns + col < int(shown.size()); ++col) {
                            const int id = shown[row * columns + col];
                            const auto pos = at + ImVec2(col * (tile + gap), 0);
                            ImGui::PushID(id);
                            ImGui::SetCursorScreenPos(pos);
                            if (ImGui::InvisibleButton("foil-option", ImVec2(tile, tileHeight),
                                                       ImGuiButtonFlags_EnableNav))
                                foilSelection = id;
                            displayCard(id, pos, ImVec2(tile, tileHeight),
                                        int(foilSelection) == id ||
                                            (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible),
                                        -1, MaterialSlot::none);
                            ImGui::PopID();
                        }
                        ImGui::SetCursorScreenPos(at + ImVec2(0, tileHeight + gap));
                        ImGui::Dummy(ImVec2(1, 0));
                    }
                if (shown.empty())
                    text(ImGui::GetCursorScreenPos() + ImVec2(0, 20 * scale), "No card of that name", 18,
                         palette().muted);
                ImGui::EndChild();
                // The chosen card, and the button that spends an upgrade on it.
                const auto chosen = p + ImVec2(gridWidth + 20 * scale, 0);
                displayCard(foilSelection, chosen, ImVec2(156, 208) * scale, false, -1, MaterialSlot::foilChoice);
                text(chosen + ImVec2(0, 216 * scale), fitted(collection.cards[foilSelection].name, 17, side), 18,
                     palette().ink);
                if (button("upgrade", "Make foil", chosen + ImVec2(0, 250) * scale, ImVec2(200, 43) * scale, true,
                           !pendingCommand))
                    send("tournament", "foil " + std::to_string(eventID) + " " + std::to_string(foilSelection));
                ImGui::SetCursorScreenPos(p + ImVec2(0, gridHeight + 8 * scale));
                ImGui::Dummy(ImVec2(1, 1));
            }
        }
        const auto bottom = ImGui::GetWindowPos() + ImVec2(30 * scale, ImGui::GetWindowSize().y - 65 * scale);
        line(bottom - ImVec2(0, 15 * scale), bottom + ImVec2(width - 60 * scale, -15 * scale));
        const auto leave = [&](std::string action) {
            if (upgrades)
                confirm("Leave " + std::to_string(upgrades) + " foil upgrades unused?", "They will be lost.",
                        "tournament", action + " " + std::to_string(eventID), "Leave");
            else
                send("tournament", action + " " + std::to_string(eventID));
        };
        if (button("leave-tournament", "Leave", bottom, ImVec2(110, 40) * scale)) {
            leave("leave");
            ImGui::CloseCurrentPopup();
        }
        if (!over && button("view-bracket", "View bracket", bottom + ImVec2(125, 0) * scale, ImVec2(160, 40) * scale)) {
            leave("ack");
            ImGui::CloseCurrentPopup();
        }
        const auto next = over                                  ? champion ? "View tournament" : "View results"
                          : announce == 1                       ? "Continue to semifinals"
                          : announce == 2                       ? "Continue to final"
                          : std::string_view(outcome) == "Draw" ? "Replay game"
                                                                : "Next game";
        if (button("next-game", next, bottom + ImVec2(width - 330 * scale, 0), ImVec2(270, 40) * scale, true,
                   !pendingCommand)) {
            if (over)
                leave("ack");
            else
                send("tournament", "continue " + std::to_string(eventID));
            ImGui::CloseCurrentPopup();
        }
        if (backPressed()) {
            leave("ack");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
void GameApp::takeTrade() {
    const auto& c = member(state, "collection");
    if (std::popcount(claimMask) != number(c, "required")) return;
    send(number(c, "trade") == 1 ? "claim" : "claim-many",
         std::to_string(number(c, "trade") == 1 ? std::countr_zero(claimMask) : claimMask));
}
void GameApp::resultModal() {
    if (label(state, "phase") != "result" || flag(state, "settling")) return;
    const auto& c = member(state, "collection");
    if (number(c, "tournamentID")) return;
    // Inspection pauses this presentation, never the settlement transaction.
    if (inspecting || showRuleReference || !confirmationTitle.empty()) {
        trade.started += ImGui::GetIO().DeltaTime;
        return;
    }
    const bool choice = flag(c, "reward"), paying = flag(c, "paying");
    const int outcome = number(c, "outcome", -1), required = number(c, "required");
    const auto& hands = member(state, "originalHands");
    const auto& owners = member(c, "transferOwners");
    std::array<int, 10> destinations{};
    int transfers = 0;
    for (int origin = 0; origin < 10; ++origin) {
        destinations[origin] = itemNumber(owners, origin, origin / 5);
        if (destinations[origin] != origin / 5) ++transfers;
    }
    const auto now = ImGui::GetTime();
    const auto advance = [&](TradeView::Phase phase) {
        trade.phase = phase;
        trade.started = now;
    };
    if (trade.phase == TradeView::None)
        advance(number(c, "trade") || number(c, "wager") ? TradeView::Gathering : TradeView::Done);
    if (trade.phase == TradeView::Gathering && now - trade.started >= 1.0)
        advance(choice ? TradeView::Selecting : TradeView::Reviewing);
    if (trade.phase == TradeView::Selecting && !choice) {
        trade.chose = true;
        advance(TradeView::Reviewing);
    }
    // The result panel shows what changed hands, so the review only waits where there is something
    // the player has not already seen: cards taken by a rule or by the opponent.
    const bool settled = !flag(c, "staked") && !paying;
    if (trade.phase == TradeView::Reviewing && settled && (trade.chose || transfers == 0 || trade.acknowledged))
        advance(TradeView::Done);
    const bool done = trade.phase == TradeView::Done;
    const bool can = flag(c, "canPlay");
    const std::string reason = done ? (can ? label(c, "notice")
                                           : label(c, "playUnavailableReason",
                                                   label(state, "opponent") + " doesn't have enough cards for a game."))
                                    : std::string{};
    const auto* event = tournament(number(member(c, "tournaments"), "notification"));
    const float reasonHeight =
        reason.empty() ? 0 : font()->CalcTextSizeA(18 * scale, 1e5f, 490 * scale, reason.c_str()).y + 24 * scale;
    // The closing dialog says how the game ended and what changed hands.
    int won = 0, lost = 0;
    for (int origin = 0; origin < 10; ++origin) {
        if (origin >= 5 && destinations[origin] == 0) ++won;
        if (origin < 5 && destinations[origin] == 1) ++lost;
    }
    const int wager = number(c, "wager");
    std::string settlement;
    const auto cards = [&](int n) {
        return n == 1 ? trs("result.oneCard", "1 card")
                      : trFmt("result.nCards", "{count} cards", {{"count", std::to_string(n)}});
    };
    if (won && lost)
        settlement = trFmt("result.wonAndLostCards", "You won {won} and lost {lost}",
                           {{"won", cards(won)}, {"lost", cards(lost)}});
    else if (won)
        settlement = trFmt("result.wonCards", "You won {cards}", {{"cards", cards(won)}});
    else if (lost)
        settlement = trFmt("result.lostCards", "You lost {cards}", {{"cards", cards(lost)}});
    if (wager && outcome >= 0) {
        const std::string goldText = trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(wager)}});
        if (settlement.empty())
            settlement = outcome == 0 ? trFmt("result.wonGold", "You won {gold}", {{"gold", goldText}})
                                      : trFmt("result.lostGold", "You lost {gold}", {{"gold", goldText}});
        else
            settlement += outcome == 0 ? trFmt("result.andWonGold", " and won {gold}", {{"gold", goldText}})
                                       : trFmt("result.andLostGold", " and lost {gold}", {{"gold", goldText}});
    }
    if (!settlement.empty()) settlement += ".";
    // The cards that changed hands are shown, not just counted.
    std::vector<int> wonCards, lostCards;
    for (int origin = 0; origin < 10; ++origin) {
        const int id = hands.is_array() ? itemNumber(hands[origin / 5], origin % 5) : -1;
        if (id < 0) continue;
        if (origin >= 5 && destinations[origin] == 0) wonCards.push_back(id);
        if (origin < 5 && destinations[origin] == 1) lostCards.push_back(id);
    }
    const float prizeW = 104 * scale, prizeH = prizeW / .75f;
    const int prizeRows = int(!wonCards.empty()) + int(!lostCards.empty());
    const bool showRowCaptions = !wonCards.empty() && !lostCards.empty();
    const float prizeRowPad = (showRowCaptions ? 46 : 20) * scale;
    const float summaryHeight = (settlement.empty() ? 96 : 132) * scale + prizeRows * (prizeH + prizeRowPad);
    const auto extent = done
                            ? ImVec2(660 * scale, 150 * scale + summaryHeight + reasonHeight + (event ? 78 * scale : 0))
                            : ImVec2(1220, 724) * scale;
    if (!ImGui::IsPopupOpen("Game result")) ImGui::OpenPopup("Game result");
    ImGui::SetNextWindowPos(frameAt + frameSize * .5f, ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(extent);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(32, 28) * scale);
    if (ImGui::BeginPopupModal("Game result", nullptr,
                               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                                   popupFlags())) {
        const auto panel = ImGui::GetWindowPos();
        surface(panel, extent);
        auto* d = ImGui::GetWindowDrawList();
        const auto origin = panel + ImVec2(32, 28) * scale;
        const float width = extent.x - 64 * scale;
        if (done) {
            float y = origin.y + 4 * scale;
            const float middle = panel.x + extent.x / 2;
            const char* heading = outcome < 0    ? trc("match.draw", "Draw")
                                  : outcome == 0 ? trc("result.victory", "Victory")
                                                 : trc("result.defeat", "Defeat");
            const ImU32 tone = outcome == 0 ? goldInk() : outcome < 0 ? palette().ink : skin().notice;
            {
                const float half = capsWidth(heading, 32, 5) * .5f + 26 * scale,
                            reach = std::max(0.f, extent.x * .5f - 44 * scale - half);
                textCaps(ImVec2(middle, y), heading, 32, tone, 5, true);
                gradientLine(d, ImVec2(middle - half - reach, y + 21 * scale), reach, fade(tone, .7f));
                gradientLine(d, ImVec2(middle + half, y + 21 * scale), reach, fade(tone, .7f));
            }
            const auto& score = member(state, "score");
            text(ImVec2(middle, y + 52 * scale),
                 std::to_string(itemNumber(score, 0)) + " – " + std::to_string(itemNumber(score, 1)), 26, palette().ink,
                 0, true);
            float rowY = y + 96 * scale;
            if (!settlement.empty()) {
                text(ImVec2(middle, rowY), settlement, 18, palette().muted, 0, true);
                rowY += 36 * scale;
            }
            int slot = 0;
            const auto prizes = [&](const std::vector<int>& cards, const char* caption, int owner) {
                if (cards.empty()) return;
                float cardsY = rowY;
                if (showRowCaptions) {
                    textCaps(ImVec2(middle, rowY), caption, 13, owner == 0 ? fade(tone, .9f) : palette().muted, 1.6f,
                             true);
                    cardsY += 26 * scale;
                }
                const float gap = 12 * scale, total = cards.size() * prizeW + (cards.size() - 1) * gap;
                for (int i = 0; i < int(cards.size()); ++i) {
                    const ImVec2 pos(middle - total * .5f + i * (prizeW + gap), cardsY);
                    ImGui::PushID(slot);
                    ImGui::SetCursorScreenPos(pos);
                    if (ImGui::InvisibleButton("result-card", ImVec2(prizeW, prizeH), ImGuiButtonFlags_EnableNav))
                        inspectCard(cards[i], false);
                    softShadow(pos, ImVec2(prizeW, prizeH), 1, 7);
                    displayCard(cards[i], pos, ImVec2(prizeW, prizeH),
                                ImGui::IsItemFocused() && ImGui::GetIO().NavVisible, owner,
                                MaterialSlot::tradeHands + slot);
                    ImGui::PopID();
                    ++slot;
                }
                rowY += prizeH + prizeRowPad;
            };
            prizes(wonCards, trc("result.won", "Won"), 0);
            prizes(lostCards, trc("result.lost", "Lost"), 1);
            y += summaryHeight;
            if (!reason.empty()) {
                text(ImVec2(panel.x + extent.x / 2, y), reason, 18, palette().muted, width, true);
                y += reasonHeight;
            }
            if (event) {
                text(ImVec2(panel.x + extent.x / 2, y), label(*event, "name"), 18, palette().accent, width, true);
                if (button("tournament-notice", trc("tournament.view", "View tournament"),
                           ImVec2(panel.x + extent.x / 2 - 95 * scale, y + 28 * scale), ImVec2(190, 36) * scale)) {
                    eventID = number(*event, "id");
                    send("tournament", "board");
                    ImGui::CloseCurrentPopup();
                }
                y += 78 * scale;
            }
            const float total = (can ? 340 : 150) * scale;
            const auto buttons = ImVec2(panel.x + (extent.x - total) / 2, panel.y + extent.y - 80 * scale);
            if (can && button("rematch", trc("result.playAgain", "Play again"), buttons, ImVec2(172, 42) * scale, true,
                              !pendingCommand)) {
                send("prepare");
                ImGui::CloseCurrentPopup();
            }
            if (button("leave", trc("common.leave", "Leave"), buttons + ImVec2(can ? 190 * scale : 0, 0),
                       ImVec2(150, 42) * scale, !can) ||
                backPressed()) {
                send("close");
                ImGui::CloseCurrentPopup();
            }
        } else {
            std::string title =
                choice ? (required == 1 ? trs("trade.chooseOne", "Choose a card")
                                        : trFmt("trade.chooseMany", "Choose {required} cards · {selected}/{required}",
                                                {{"required", std::to_string(required)},
                                                 {"selected", std::to_string(std::popcount(claimMask))}}))
                : outcome < 0 ? trs("match.draw", "Draw")
                : outcome == 0
                    ? trs("match.youWin", "You Win!")
                    : trFmt("trade.opponentChoice", "{opponent}’s choice", {{"opponent", label(state, "opponent")}});
            text(origin + ImVec2(width / 2, 0), title, 26, palette().ink, width, true);
            const float gap = 16 * scale, w = 160 * scale, h = w / .75f;
            std::array<ImVec2, 10> positions{};
            const float elapsed = float(now - trade.started), left = origin.x + (width - 5 * w - 4 * gap) * .5f;
            const bool selectable = trade.phase == TradeView::Selecting && !pendingCommand;
            for (int player = 0; player < 2; ++player) {
                const float y = origin.y + (64 + (1 - player) * 268) * scale;
                text(ImVec2(left, y), player ? label(state, "opponent") : trs("common.you", "You"), 21,
                     palette().muted);
                for (int slot = 0; slot < 5; ++slot) {
                    const int index = player * 5 + slot, id = hands.is_array() ? itemNumber(hands[player], slot) : -1;
                    if (id < 0) continue;
                    const bool moving = destinations[index] != player;
                    const bool selected = choice ? player == 1 && (claimMask & (1u << slot)) : moving;
                    const auto pos = ImVec2(left + slot * (w + gap), y + 34 * scale);
                    positions[index] = pos;
                    ImGui::PushID(index);
                    ImGui::SetCursorScreenPos(pos - ImVec2(0, selected ? 14 * scale : 0));
                    const bool hit = ImGui::InvisibleButton("trade-card", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
                    if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) trade.inspected = index;
                    if (hit && selectable && player == 1) {
                        const auto bit = 1u << slot;
                        if (claimMask & bit)
                            claimMask &= ~bit;
                        else if (required == 1)
                            claimMask = bit;
                        else if (std::popcount(claimMask) < required)
                            claimMask |= bit;
                    }
                    if (inspectRequested() || (hit && (!choice || player == 0))) inspectCard(id);
                    const bool inFlight = trade.phase == TradeView::Gathering && (trade.sourceMask & (1u << index)) &&
                                          elapsed < .58 + index * .045;
                    if (!inFlight)
                        displayCard(id, pos - ImVec2(0, selected ? 14 * scale : 0), ImVec2(w, h), selected, player,
                                    MaterialSlot::tradeHands + index);
                    ImGui::PopID();
                }
            }
            auto footer = origin + ImVec2(0, extent.y - 96 * scale);
            line(footer, footer + ImVec2(width, 0));
            footer.y += 22 * scale;
            const int wager = number(c, "wager");
            if (wager)
                text(footer + ImVec2(0, 5 * scale),
                     outcome < 0
                         ? trFmt("trade.goldReturned", "{amount} gold returned", {{"amount", std::to_string(wager)}})
                         : std::string(outcome == 0 ? "+" : "−") +
                               trFmt("common.goldAmount", "{amount} gold", {{"amount", std::to_string(wager)}}),
                     26, outcome == 1 ? lossInk() : palette().accent);
            if (!label(c, "notice").empty())
                text(footer + ImVec2(250 * scale, 8 * scale), label(c, "notice"), 15, palette().muted,
                     width - 610 * scale);
            else {
                // The dialog covers the window's own prompts, so it shows the ones that apply here.
                float x = footer.x + 250 * scale;
                x += keyPrompt("Mouse1", "360_A", trc("prompt.select", "Select"), ImVec2(x, footer.y + 5 * scale)) +
                     26 * scale;
                x += keyPrompt("Mouse2", "360_Y", trc("prompt.inspect", "Inspect"), ImVec2(x, footer.y + 5 * scale)) +
                     26 * scale;
                if (choice)
                    text(ImVec2(x, footer.y + 11 * scale),
                         trs("trade.chooseWinningsHint", "Choose your winnings to go on."), 15, palette().muted);
            }
            if (button("trade-inspect", trc("prompt.inspect", "Inspect"), footer + ImVec2(width - 302 * scale, 0),
                       ImVec2(126, 40) * scale)) {
                const int index = trade.inspected;
                inspectCard(itemNumber(hands[index / 5], index % 5));
            }
            if (choice || paying)
                if (button("take-cards", paying ? trc("common.retry", "Retry") : trc("common.confirm", "Confirm"),
                           footer + ImVec2(width - 150 * scale, 0), ImVec2(150, 40) * scale, true,
                           paying || selectable && std::popcount(claimMask) == required)) {
                    if (paying)
                        send("payout");
                    else
                        takeTrade();
                }
            // Cards taken by a rule or by the opponent stay up until the player has seen them.
            if (trade.phase == TradeView::Reviewing && settled && !trade.chose && transfers > 0)
                if (button("trade-continue", trc("common.continue", "Continue"),
                           footer + ImVec2(width - 150 * scale, 0), ImVec2(150, 40) * scale, true))
                    trade.acknowledged = true;
            // Render the gathering flights above the panel, at full colour.
            d->PushClipRect(frameAt, frameAt + frameSize, false);
            for (int index = 0; index < 10; ++index) {
                const int player = index / 5, id = hands.is_array() ? itemNumber(hands[player], index % 5) : -1;
                if (id < 0) continue;
                if (trade.phase == TradeView::Gathering && (trade.sourceMask & (1u << index))) {
                    const float t = std::clamp((elapsed - index * .045f) / .58f, 0.f, 1.f),
                                ease = 1 - std::pow(1 - t, 3);
                    if (t < 1)
                        displayCard(id, trade.sources[index] + (positions[index] - trade.sources[index]) * ease,
                                    trade.sizes[index] + (ImVec2(w, h) - trade.sizes[index]) * ease, false, player,
                                    MaterialSlot::tradeHands + index);
                }
            }
            d->PopClipRect();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
}
