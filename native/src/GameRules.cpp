#include "GameApp.h"
#include "Announcements.h"
namespace preview {
void GameApp::rules(ImVec2 at, ImVec2 size) {
    const float nav = AlbumLayout::navigation * scale, gap = AlbumLayout::gap * scale;
    line(at + ImVec2(nav + gap * .5f, 0), at + ImVec2(nav + gap * .5f, size.y));
    ImGui::SetCursorScreenPos(at);
    ImGui::BeginChild("rule-chapters", ImVec2(nav, size.y), ImGuiChildFlags_NavFlattened);
    const float navWidth = nav - 20 * scale;
    for (const auto& page : arrayMember(reference, "pages")) {
        const auto id = label(page, "id");
        const auto pos = ImGui::GetCursorScreenPos();
        if (chapter(id, label(page, "title"), pos, ImVec2(navWidth, 41 * scale), topic == id)) {
            topic = id;
            demoStep = 0;
            demoSelected = false;
            demoChanged = ImGui::GetTime();
        }
    }
    ImGui::EndChild();
    const auto origin = at + ImVec2(nav + gap, 0);
    ImGui::SetCursorScreenPos(origin);
    ImGui::BeginChild("rule-content", ImVec2(size.x - nav - gap, size.y), ImGuiChildFlags_NavFlattened);
    const float width = ImGui::GetContentRegionAvail().x - 12 * scale;
    struct EndChild {
        ~EndChild() { ImGui::EndChild(); }
    } endChild;
    const Json* page = nullptr;
    for (const auto& p : arrayMember(reference, "pages"))
        if (label(p, "id") == topic) page = &p;
    if (!page) return;
    ImGui::SetCursorScreenPos(origin);
    textBlock(label(*page, "title"), width, 32, palette().accent);
    ImGui::Dummy(ImVec2(0, 15 * scale));
    // A paragraph is easiest to read at about seventy characters a line.
    textBlock(label(*page, "copy"), std::min(width, 780 * scale), 18, fade(palette().ink, .82f));
    ImGui::Dummy(ImVec2(0, 18 * scale));
    const auto top = ImGui::GetCursorScreenPos();
    if (topic == "trade") {
        ImGui::SetCursorScreenPos(top);
        ImGui::BeginChild("trade-reference", ImVec2(width, at.y + size.y - top.y), ImGuiChildFlags_NavFlattened);
        for (const auto& trade : arrayMember(reference, "trades")) {
            const auto pos = ImGui::GetCursorScreenPos();
            textBlock(label(trade, "title"), width, 26, palette().accent);
            ImGui::Dummy(ImVec2(0, 8 * scale));
            textBlock(label(trade, "copy"), width - 20 * scale, 18, palette().ink);
            ImGui::Dummy(ImVec2(0, 24 * scale));
            line(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + ImVec2(width, 0));
            ImGui::Dummy(ImVec2(0, 15 * scale));
        }
        ImGui::EndChild();
        return;
    }
    const auto& demos = member(reference, "demos");
    if (!demos.contains(topic) || !demos[topic].is_array() || demos[topic].empty()) return;
    const auto& frames = demos[topic];
    demoStep = std::clamp(demoStep, 0, int(frames.size()) - 1);
    const auto& frame = frames[demoStep];
    const bool still = topic == "open" || topic == "threeopen";
    const float available = at.y + size.y - top.y - (still ? 20 : 104) * scale;
    table(frame, top, ImVec2(width, available), true);
    if (still) return;
    auto footer = ImVec2(origin.x, top.y + available + 10 * scale);
    std::string caption = label(frame, "caption");
    if (demoSelected && number(frame, "square", -1) >= 0)
        caption = trs("rules.placeHighlighted", "Place the card on the highlighted square.");
    text(footer + ImVec2(width / 2, 0), caption, 18, palette().ink, width, true);
    footer.y = at.y + size.y - 38 * scale;
    const auto controls = footer + ImVec2((width - 445 * scale) * .5f, 0);
    if (button("demo-back", trc("rules.back", "← Back"), controls, ImVec2(98, 36) * scale, false, demoStep > 0)) {
        --demoStep;
        demoSelected = false;
    }
    text(controls + ImVec2(142, 9.5f) * scale, std::to_string(demoStep + 1) + " / " + std::to_string(frames.size()), 18,
         palette().muted, 0, true);
    if (button("demo-next", trc("rules.next", "Next →"), controls + ImVec2(186, 0) * scale, ImVec2(104, 36) * scale,
               false, demoStep + 1 < int(frames.size()) && number(frame, "hand", -1) < 0)) {
        ++demoStep;
        demoSelected = false;
    }
    if (button("demo-replay", trc("rules.startAgain", "Start again"), controls + ImVec2(320, 0) * scale,
               ImVec2(125, 36) * scale)) {
        demoStep = 0;
        demoSelected = false;
    }
}
void GameApp::rulesModal() {
    if (!showRuleReference) return;
    if (!ImGui::IsPopupOpen("Rules")) ImGui::OpenPopup("Rules");
    const auto display = ImGui::GetIO().DisplaySize;
    const bool inMatch = label(state, "screen") == "match";
    const ImVec2 extent =
        inMatch ? ImVec2(std::min(display.x * .46f, 680 * scale), std::min(display.y - 40 * scale, 860 * scale))
                : ImVec2(std::min(display.x - 35 * scale, 1260 * scale), std::min(display.y - 35 * scale, 880 * scale));
    if (inMatch)
        ImGui::SetNextWindowPos(ImVec2(display.x - 20 * scale, display.y * .5f), ImGuiCond_Always, ImVec2(1.f, .5f));
    else
        ImGui::SetNextWindowPos(display * .5f, ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(extent);
    if (ImGui::BeginPopupModal("Rules", nullptr, ImGuiWindowFlags_NoDecoration | popupFlags())) {
        popupSurface();
        const auto at = ImGui::GetWindowPos() + ImVec2(25, 22) * scale;
        text(at, trs("nav.rules", "Rules"), 26, palette().accent);
        bool leave = false;
        const char* closeText = trc("common.close", "Close");
        const float promptWidth = keyPrompt("Esc", "360_B", closeText, ImVec2(-1e5f, -1e5f));
        keyPrompt("Esc", "360_B", closeText, at + ImVec2(extent.x - 50 * scale - promptWidth, 2 * scale), &leave,
                  "close-rules");
        if (leave || backPressed()) {
            showRuleReference = false;
            ImGui::CloseCurrentPopup();
        }
        line(at + ImVec2(0, 41 * scale), at + ImVec2(extent.x - 50 * scale, 41 * scale));
        rules(at + ImVec2(0, 61) * scale, extent - ImVec2(50, 110) * scale);
        ImGui::EndPopup();
    }
}
void GameApp::lessonPanel(ImVec2 at, ImVec2 size) {
    const auto& frame = member(state, "lesson");
    text(at, trs("rules.howToPlay", "How to play"), 26, palette().accent);
    ruleChips(at + ImVec2(220, 0) * scale, size.x - 220 * scale, number(frame, "rules"));
    table(frame, at + ImVec2(0, 50) * scale, size - ImVec2(0, 160) * scale, true, true);
    std::string caption = label(frame, "caption");
    if (caption.empty())
        for (const char* source : {"demos", "guided"})
            for (const auto& frames : member(reference, source)) {
                for (const auto& f : frames)
                    if (number(f, "step") == number(frame, "step") && flag(f, "riftTour") == flag(frame, "riftTour") &&
                        flag(f, "affinityTour") == flag(frame, "affinityTour") &&
                        flag(f, "sameLesson") == flag(frame, "sameLesson") &&
                        flag(f, "plusLesson") == flag(frame, "plusLesson") &&
                        f.value("workshopRule", 0u) == frame.value("workshopRule", 0u))
                        caption = label(f, "caption");
            }
    if (demoSelected && number(frame, "hand", -1) >= 0)
        caption = trs("rules.placeHighlighted", "Place the card on the highlighted square.");
    text(at + ImVec2(size.x / 2, size.y - 92 * scale), caption, 21, palette().ink, size.x, true);
    const auto buttons = at + ImVec2(size.x / 2 - 180 * scale, size.y - 39 * scale);
    if (button("replay-lesson", trc("rules.startAgain", "Start again"), buttons, ImVec2(140, 38) * scale))
        send("lesson", "replay");
    const bool ended = number(frame, "step") >= number(frame, "total");
    if (ended) {
        if (button("lesson-play", trc("lobby.play", "Play"), buttons + ImVec2(155, 0) * scale, ImVec2(170, 38) * scale,
                   true))
            send("lesson", "play");
    } else if (number(frame, "hand", -1) < 0) {
        if (button("lesson-next", trc("rules.next", "Next →"), buttons + ImVec2(155, 0) * scale,
                   ImVec2(170, 38) * scale, true))
            send("lesson", "next");
    }
}
}
