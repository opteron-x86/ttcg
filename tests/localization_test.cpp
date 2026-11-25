#include "Localization.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace ttcg;

int main() {
    // 1. Skyrim INI language mapping & code normalization.
    assert(skyrimLanguageToLocale("ENGLISH") == "en");
    assert(skyrimLanguageToLocale("French") == "fr");
    assert(skyrimLanguageToLocale("GERMAN") == "de");
    assert(skyrimLanguageToLocale("RUSSIAN") == "ru");
    assert(skyrimLanguageToLocale("JAPANESE") == "ja");
    assert(skyrimLanguageToLocale("CHINESE") == "zh-cn");
    assert(skyrimLanguageToLocale("TRADITIONALCHINESE") == "zh-tw");
    assert(skyrimLanguageToLocale("KOREAN") == "ko");
    assert(skyrimLanguageToLocale("PORTUGUESE") == "pt-br");
    assert(skyrimLanguageToLocale("") == "en");

    assert(normalizeLocaleCode("  fr_FR ") == "fr-fr");
    assert(normalizeLocaleCode("../evil") == "evil");
    assert(normalizeLocaleCode("") == "auto");
    assert(!safeLocaleAssetName("../font.ttf"));
    assert(!safeLocaleAssetName("sub/font.ttf"));
    assert(safeLocaleAssetName("CustomFont.ttf"));

    // 2. Loading repository's bundled English reference locale.
    Localizer repoLoc;
    assert(repoLoc.load(std::filesystem::current_path(), "auto", "ENGLISH"));
    assert(repoLoc.active() == "en");
    assert(repoLoc.tr("lobby.play", "fallback") == "Play");
    assert(repoLoc.cardName("murkwater-goblin", "fallback") == "Murkwater Goblin");
    assert(repoLoc.ruleName("Sudden Death") == "Sudden Death");
    assert(repoLoc.hold("Whiterun") == "Whiterun");
    assert(repoLoc.rarity("Legendary") == "Legendary");

    // 3. Synthetic community translation pack: partial overlay, placeholder reordering,
    //    custom rules.json, custom font, and clean English fallback for untranslated keys.
    const auto tmp = std::filesystem::temp_directory_path() / "ttcg_locale_unit_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    std::filesystem::create_directories(tmp / "TesseraUI/locale/en");
    std::filesystem::create_directories(tmp / "TesseraUI/locale/ja");
    std::filesystem::create_directories(tmp / "TesseraUI/locale/pt");
    {
        std::ofstream(tmp / "TesseraUI/rules.json") << R"({"pages":[],"trades":[],"demos":{}})";
        std::ofstream(tmp / "TesseraUI/locale/en/meta.json")
            << R"({"code":"en","name":"English","nativeName":"English"})";
        std::ofstream(tmp / "TesseraUI/locale/en/ui.json")
            << R"({"lobby.play":"Play","deck.powerCap":"Deck Power {power} / {cap}","only.english":"English Only"})";
        std::ofstream(tmp / "TesseraUI/locale/en/cards.json")
            << R"({"murkwater-goblin":"Murkwater Goblin","frostbite-spider":"Frostbite Spider"})";

        std::ofstream(tmp / "TesseraUI/locale/ja/meta.json")
            << R"({"code":"ja","name":"Japanese","nativeName":"日本語","font":"custom.ttf"})";
        std::ofstream(tmp / "TesseraUI/locale/ja/ui.json")
            << R"({"lobby.play":"対戦","deck.powerCap":"上限 {cap} 中 {power} パワー"})";
        std::ofstream(tmp / "TesseraUI/locale/ja/cards.json")
            << R"({"murkwater-goblin":"マークウォーター・ゴブリン"})";
        std::ofstream(tmp / "TesseraUI/locale/ja/rules.json") << R"({"pages":[{"id":"play"}],"trades":[],"demos":{}})";
        std::ofstream(tmp / "TesseraUI/locale/ja/custom.ttf") << "dummy";

        std::ofstream(tmp / "TesseraUI/locale/pt/meta.json")
            << R"({"code":"pt","name":"Portuguese","nativeName":"Português"})";
        std::ofstream(tmp / "TesseraUI/locale/pt/ui.json") << R"({"lobby.play":"Jogar"})";
    }

    const auto discovered = discoverLocales(tmp);
    assert(discovered.size() == 3);
    assert(discovered[0].code == "en");
    assert(discovered[1].code == "ja" && discovered[1].nativeName == "日本語");
    assert(discovered[2].code == "pt");

    // Auto-detect Japanese from Skyrim sLanguage.
    Localizer ja;
    assert(ja.load(tmp, "auto", "JAPANESE"));
    assert(ja.active() == "ja");
    assert(ja.detected() == "ja");
    assert(ja.tr("lobby.play", "Play") == "対戦");
    // Missing key falls back cleanly to English.
    assert(ja.tr("only.english", "fallback") == "English Only");
    // Non-existent key falls back to inline fallback.
    assert(ja.tr("missing.key", "Inline") == "Inline");
    // Reordered placeholders and non-recursive substitution (value containing {cap} is not re-expanded).
    assert(ja.fmt("deck.powerCap", "{power}/{cap}", {{"power", "{cap}"}, {"cap", "165"}}) == "上限 165 中 {cap} パワー");
    // Card name override + fallback.
    assert(ja.cardName("murkwater-goblin", "Murkwater Goblin") == "マークウォーター・ゴブリン");
    assert(ja.cardName("frostbite-spider", "Frostbite Spider") == "Frostbite Spider");
    // Locale-specific rules.json and custom font resolved.
    assert(ja.rulesPath() == tmp / "TesseraUI/locale/ja/rules.json");
    assert(ja.fontPath() == tmp / "TesseraUI/locale/ja/custom.ttf");

    // Hyphenated fallback: PORTUGUESE -> pt-br -> falls back to installed "pt" folder.
    Localizer pt;
    assert(pt.load(tmp, "auto", "PORTUGUESE"));
    assert(pt.active() == "pt");
    assert(pt.tr("lobby.play", "Play") == "Jogar");
    assert(pt.rulesPath() == tmp / "TesseraUI/rules.json");

    // Explicit override ignores Skyrim sLanguage.
    Localizer forcedEn;
    assert(forcedEn.load(tmp, "en", "JAPANESE"));
    assert(forcedEn.active() == "en");
    assert(forcedEn.tr("lobby.play", "Play") == "Play");

    std::filesystem::remove_all(tmp, ec);
    std::cout << "Localization tests passed.\n";
    return 0;
}
