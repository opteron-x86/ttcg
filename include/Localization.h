#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ttcg {

struct LocaleInfo {
    std::string code;
    std::string name;
    std::string nativeName;
    std::string fontFile;
};

struct LocaleStringHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view sv) const noexcept { return std::hash<std::string_view>{}(sv); }
    std::size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
    std::size_t operator()(const char* s) const noexcept { return std::hash<std::string_view>{}(s); }
};

inline std::string localeSlug(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    bool dash = false;
    for (unsigned char ch : raw) {
        if (std::isalnum(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
            dash = false;
        } else if (!out.empty() && !dash) {
            out.push_back('-');
            dash = true;
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}

inline std::string normalizeLocaleCode(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char ch : raw) {
        if (std::isalnum(ch))
            out.push_back(static_cast<char>(std::tolower(ch)));
        else if (ch == '-' || ch == '_')
            out.push_back('-');
    }
    while (!out.empty() && out.front() == '-') out.erase(out.begin());
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty() || out.size() > 32) return "auto";
    return out;
}

inline std::string skyrimLanguageToLocale(std::string_view skyrimLanguage) {
    std::string upper;
    upper.reserve(skyrimLanguage.size());
    for (unsigned char ch : skyrimLanguage)
        if (std::isalnum(ch)) upper.push_back(static_cast<char>(std::toupper(ch)));
    if (upper.empty() || upper == "ENGLISH" || upper == "EN") return "en";
    if (upper == "FRENCH" || upper == "FR") return "fr";
    if (upper == "GERMAN" || upper == "DE") return "de";
    if (upper == "SPANISH" || upper == "ES") return "es";
    if (upper == "ITALIAN" || upper == "IT") return "it";
    if (upper == "RUSSIAN" || upper == "RU") return "ru";
    if (upper == "POLISH" || upper == "PL") return "pl";
    if (upper == "JAPANESE" || upper == "JA" || upper == "JP") return "ja";
    if (upper == "CHINESE" || upper == "SCHINESE" || upper == "SIMPLIFIEDCHINESE" || upper == "ZHCN" || upper == "ZH")
        return "zh-cn";
    if (upper == "TCHINESE" || upper == "TRADITIONALCHINESE" || upper == "ZHTW") return "zh-tw";
    if (upper == "KOREAN" || upper == "KO" || upper == "KR") return "ko";
    if (upper == "PORTUGUESE" || upper == "BRAZILIAN" || upper == "PTBR" || upper == "PT") return "pt-br";
    if (upper == "CZECH" || upper == "CS" || upper == "CZ") return "cs";
    if (upper == "TURKISH" || upper == "TR") return "tr";
    if (upper == "UKRAINIAN" || upper == "UK" || upper == "UA") return "uk";
    const auto normalized = normalizeLocaleCode(skyrimLanguage);
    return normalized == "auto" ? "en" : normalized;
}

inline bool safeLocaleAssetName(std::string_view name) {
    return !name.empty() && name.find('/') == std::string_view::npos && name.find('\\') == std::string_view::npos &&
           name.find("..") == std::string_view::npos;
}

inline std::vector<LocaleInfo> discoverLocales(const std::filesystem::path& tesseraRoot) {
    std::vector<LocaleInfo> result;
    const auto base = tesseraRoot / "TesseraUI" / "locale";
    std::error_code ec;
    if (std::filesystem::is_directory(base, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(base, ec)) {
            if (!entry.is_directory(ec)) continue;
            const auto code = normalizeLocaleCode(entry.path().filename().string());
            if (code == "auto") continue;
            const auto metaPath = entry.path() / "meta.json";
            const auto uiPath = entry.path() / "ui.json";
            if (!std::filesystem::is_regular_file(metaPath, ec) && !std::filesystem::is_regular_file(uiPath, ec))
                continue;
            LocaleInfo info{code, code, code, ""};
            if (std::filesystem::is_regular_file(metaPath, ec)) {
                std::ifstream file(metaPath);
                const auto meta = nlohmann::json::parse(file, nullptr, false);
                if (meta.is_object()) {
                    if (meta.contains("name") && meta["name"].is_string() && !meta["name"].get<std::string>().empty())
                        info.name = meta["name"].get<std::string>();
                    if (meta.contains("nativeName") && meta["nativeName"].is_string() &&
                        !meta["nativeName"].get<std::string>().empty())
                        info.nativeName = meta["nativeName"].get<std::string>();
                    else
                        info.nativeName = info.name;
                    if (meta.contains("font") && meta["font"].is_string()) {
                        const auto f = meta["font"].get<std::string>();
                        if (safeLocaleAssetName(f)) info.fontFile = f;
                    }
                }
            }
            if (info.code == "en" && info.name == "en") info.name = info.nativeName = "English";
            result.push_back(std::move(info));
        }
    }
    const bool hasEnglish =
        std::any_of(result.begin(), result.end(), [](const LocaleInfo& i) { return i.code == "en"; });
    if (!hasEnglish) result.push_back({"en", "English", "English", ""});
    std::sort(result.begin(), result.end(), [](const LocaleInfo& a, const LocaleInfo& b) {
        if ((a.code == "en") != (b.code == "en")) return a.code == "en";
        return a.code < b.code;
    });
    return result;
}

class Localizer {
    using StringMap = std::unordered_map<std::string, std::string, LocaleStringHash, std::equal_to<>>;
    StringMap strings_;
    StringMap cards_;
    std::string requested_ = "auto";
    std::string detected_ = "en";
    std::string active_ = "en";
    std::filesystem::path fontPath_;
    std::filesystem::path rulesPath_;
    std::vector<LocaleInfo> available_;

    static void mergeJsonFile(const std::filesystem::path& path, StringMap& out) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return;
        std::ifstream file(path);
        const auto doc = nlohmann::json::parse(file, nullptr, false);
        if (!doc.is_object()) return;
        for (const auto& [k, v] : doc.items())
            if (v.is_string()) out[k] = v.get<std::string>();
    }

    const LocaleInfo* findAvailable(std::string_view code) const {
        for (const auto& info : available_)
            if (info.code == code) return &info;
        return nullptr;
    }

public:
    bool load(const std::filesystem::path& tesseraRoot, std::string_view requested = "auto",
              std::string_view skyrimLanguage = "ENGLISH") {
        strings_.clear();
        cards_.clear();
        fontPath_.clear();
        available_ = discoverLocales(tesseraRoot);
        detected_ = skyrimLanguageToLocale(skyrimLanguage);
        requested_ = normalizeLocaleCode(requested);
        std::string target = requested_ == "auto" ? detected_ : requested_;

        const auto localeDir = tesseraRoot / "TesseraUI" / "locale";
        const LocaleInfo* chosen = findAvailable(target);
        if (!chosen) {
            if (const auto dash = target.find('-'); dash != std::string::npos)
                chosen = findAvailable(target.substr(0, dash));
        }
        active_ = chosen ? chosen->code : "en";

        mergeJsonFile(localeDir / "en" / "ui.json", strings_);
        mergeJsonFile(localeDir / "en" / "cards.json", cards_);
        if (active_ != "en") {
            mergeJsonFile(localeDir / active_ / "ui.json", strings_);
            mergeJsonFile(localeDir / active_ / "cards.json", cards_);
        }

        std::error_code ec;
        const auto localizedRules = localeDir / active_ / "rules.json";
        if (std::filesystem::is_regular_file(localizedRules, ec))
            rulesPath_ = localizedRules;
        else
            rulesPath_ = tesseraRoot / "TesseraUI" / "rules.json";

        const auto activeDir = localeDir / active_;
        if (chosen && !chosen->fontFile.empty() && safeLocaleAssetName(chosen->fontFile)) {
            const auto candidate = activeDir / chosen->fontFile;
            if (std::filesystem::is_regular_file(candidate, ec)) fontPath_ = candidate;
        }
        if (fontPath_.empty()) {
            for (const char* name : {"font.ttf", "font.otf", "font.ttc"}) {
                const auto candidate = activeDir / name;
                if (std::filesystem::is_regular_file(candidate, ec)) {
                    fontPath_ = candidate;
                    break;
                }
            }
        }
        return !strings_.empty();
    }

    const std::string& requested() const { return requested_; }
    const std::string& detected() const { return detected_; }
    const std::string& active() const { return active_; }
    const std::filesystem::path& fontPath() const { return fontPath_; }
    const std::filesystem::path& rulesPath() const { return rulesPath_; }
    const std::vector<LocaleInfo>& available() const { return available_; }

    std::string_view tr(std::string_view key, std::string_view fallback) const {
        if (const auto it = strings_.find(key); it != strings_.end() && !it->second.empty()) return it->second;
        return fallback;
    }

    const char* trc(std::string_view key, const char* fallback) const {
        if (const auto it = strings_.find(key); it != strings_.end() && !it->second.empty()) return it->second.c_str();
        return fallback;
    }

    std::string fmt(std::string_view key, std::string_view fallback,
                    std::initializer_list<std::pair<std::string_view, std::string>> args) const {
        const std::string_view tmpl = tr(key, fallback);
        std::string out;
        out.reserve(tmpl.size() + 32);
        for (std::size_t i = 0; i < tmpl.size();) {
            if (tmpl[i] == '{') {
                const auto close = tmpl.find('}', i + 1);
                if (close != std::string_view::npos) {
                    const auto name = tmpl.substr(i + 1, close - i - 1);
                    bool replaced = false;
                    for (const auto& [k, v] : args) {
                        if (k == name) {
                            out += v;
                            replaced = true;
                            break;
                        }
                    }
                    if (replaced) {
                        i = close + 1;
                        continue;
                    }
                }
            }
            out.push_back(tmpl[i++]);
        }
        return out;
    }

    std::string_view cardName(std::string_view slug, std::string_view fallback) const {
        if (const auto it = cards_.find(slug); it != cards_.end() && !it->second.empty()) return it->second;
        return fallback;
    }

    std::string_view prefixed(std::string_view prefix, std::string_view english) const {
        if (english.empty()) return english;
        const auto slug = localeSlug(english);
        if (slug.empty()) return english;
        std::string key;
        key.reserve(prefix.size() + slug.size());
        key.append(prefix);
        key.append(slug);
        return tr(key, english);
    }

    std::string_view ruleName(std::string_view english) const { return prefixed("rule.", english); }
    std::string_view tradeName(std::string_view english) const { return prefixed("trade.", english); }
    std::string_view rarity(std::string_view english) const { return prefixed("rarity.", english); }
    std::string_view affinity(std::string_view english) const { return prefixed("affinity.", english); }
    std::string_view group(std::string_view english) const { return prefixed("group.", english); }
    std::string_view hold(std::string_view english) const { return prefixed("hold.", english); }
    std::string_view skill(std::string_view english) const { return prefixed("skill.", english); }
    std::string_view circuit(std::string_view english) const { return prefixed("circuit.", english); }
    std::string_view reputation(std::string_view english) const { return prefixed("reputation.", english); }
};

} // namespace ttcg
