# Translating Tessera Trading Card Game

Tessera TCG ships with drop-in, zero-compile localization for its native interface, rule guide, and card library. Community translations can be packaged as standalone mods without editing `TTCG.dll`.

## How Language Selection Works

- By default (`[Interface] Language=auto` in `Data\SKSE\Plugins\TTCG.ini`), Tessera reads Skyrim's `sLanguage` INI setting and loads the matching folder under `Data\TesseraUI\locale\<code>\`.
- Players can also switch languages at any time in **Settings → Appearance → General → Language** (changes apply immediately and are saved to `TTCG.ini`).
- Any untranslated key automatically falls back to English, so partial translations work cleanly without blank labels or raw keys.
- In-game Skyrim NPC names are read live from Skyrim's engine (`TESNPC`), so opponent names in lobbies, journals, and trophy lists automatically match your Skyrim language or NPC translation mods.

### Built-in `sLanguage` Mapping

| Skyrim `sLanguage` | Locale Folder |
|---|---|
| `ENGLISH` | `en` |
| `FRENCH` | `fr` |
| `GERMAN` | `de` |
| `SPANISH` | `es` |
| `ITALIAN` | `it` |
| `RUSSIAN` | `ru` |
| `POLISH` | `pl` |
| `JAPANESE` | `ja` |
| `CHINESE` / `SCHINESE` | `zh-cn` |
| `TCHINESE` / `TRADITIONALCHINESE` | `zh-tw` |
| `KOREAN` | `ko` |
| `PORTUGUESE` / `BRAZILIAN` | `pt-br` |
| `CZECH` | `cs` |
| `TURKISH` | `tr` |
| `UKRAINIAN` | `uk` |

Hyphenated codes also fall back to their base code if present (for example, `pt-br` falls back to `pt` if `TesseraUI/locale/pt/` is installed).

## Creating a Translation Pack

1. Copy `Data\TesseraUI\locale\en\` to `Data\TesseraUI\locale\<code>\` (for example `fr`, `de`, `ru`, `ja`, `zh-cn`, `ko`).
2. Update `meta.json`:
   ```json
   {
     "code": "fr",
     "name": "French",
     "nativeName": "Français"
   }
   ```
3. Translate the values in `ui.json` (UTF-8):
   - Keep every `{placeholder}` name intact (for example `{power}`, `{cap}`, `{amount}`, `{opponent}`). You may freely reorder placeholders to fit your language's grammar.
   - Keys you omit fall back cleanly to English.
4. *(Optional)* Translate card names in `cards.json`:
   - Keys are stable card slugs (for example `"murkwater-goblin": "..."`).
   - Album and shop search matches both the localized card name and the English name.
   - Card expansion addons can also be translated simply by adding their card slugs to `cards.json`.
5. *(Optional)* Translate the Rules Guide & interactive lessons:
   - Copy `Data\TesseraUI\rules.json` into `Data\TesseraUI\locale\<code>\rules.json` and translate `title`, `copy`, and demo `caption` strings.
   - Keep every page's `"id"` field unchanged (for example `"play"`, `"same"`, `"plus"`, `"suddenDeath"`).

## Fonts & Non-Latin Scripts

Tessera's Dear ImGui 1.92 frontend dynamically rasterizes glyphs on demand:
- **Latin Extended, Cyrillic, and Greek** are covered by the bundled Liberation fonts plus Windows `segoeui.ttf`.
- **Japanese, Simplified Chinese, Traditional Chinese, and Korean** automatically merge standard Windows fallback fonts (`YuGothR.ttc` / `meiryo.ttc`, `msyh.ttc`, `msjh.ttc`, `malgun.ttf`) when present.
- To ship a custom font for a specific language, place a `.ttf`, `.otf`, or `.ttc` file inside `TesseraUI/locale/<code>/` and either name it `font.ttf` or reference it in `meta.json`:
  ```json
  {
    "code": "ja",
    "name": "Japanese",
    "nativeName": "日本語",
    "font": "MyCustomFont.ttf"
  }
  ```

## Validating a Translation

From the repository root, run:

```bash
python3 tools/validate-locale.py TesseraUI/locale/<code>
```

The validator checks JSON syntax, `meta.json` fields, custom font references, `{placeholder}` consistency, `rules.json` page IDs, and prints translation coverage percentages.

## Translating `Tessera TCG.esp`

In-world Skyrim records (dialogue lines, courier letters, pack item names, quest objectives, and shopkeeper greetings) live in `Tessera TCG.esp` and can be translated with standard Skyrim tools such as **xTranslator** or **SSEEdit** and distributed alongside your `TesseraUI/locale/<code>/` folder.
