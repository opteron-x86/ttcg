#!/usr/bin/env python3
"""Validate Tessera TCG locale folders for translators and CI."""
from pathlib import Path
import argparse
import importlib.util
import json
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
PLACEHOLDER = re.compile(r'\{([A-Za-z0-9_]+)\}')


def load_template_module():
    spec = importlib.util.spec_from_file_location('build_locale_template', ROOT / 'tools' / 'build-locale-template.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def placeholders(text: str) -> set[str]:
    return set(PLACEHOLDER.findall(text))


def validate_locale_dir(locale_dir: Path, ref_ui: dict[str, str], ref_cards: dict[str, str],
                        ref_rules: dict) -> tuple[list[str], list[str], dict[str, str]]:
    errors: list[str] = []
    warnings: list[str] = []
    stats: dict[str, str] = {}

    if not locale_dir.is_dir():
        return [f'Locale directory does not exist: {locale_dir}'], [], {}

    meta_path = locale_dir / 'meta.json'
    if not meta_path.is_file():
        errors.append('Missing meta.json')
    else:
        try:
            meta = json.loads(meta_path.read_text(encoding='utf-8'))
            if not isinstance(meta, dict):
                errors.append('meta.json must be a JSON object')
            else:
                for field in ('code', 'name', 'nativeName'):
                    if not isinstance(meta.get(field), str) or not meta[field].strip():
                        errors.append(f'meta.json missing non-empty string field "{field}"')
                font = meta.get('font')
                if font is not None:
                    if not isinstance(font, str) or '/' in font or '\\' in font or '..' in font:
                        errors.append(f'meta.json "font" must be a filename inside the locale folder: {font!r}')
                    elif font and not (locale_dir / font).is_file():
                        errors.append(f'meta.json references missing font file: {font}')
        except Exception as exc:
            errors.append(f'Invalid meta.json: {exc}')

    ui_path = locale_dir / 'ui.json'
    if ui_path.is_file():
        try:
            ui = json.loads(ui_path.read_text(encoding='utf-8'))
            if not isinstance(ui, dict):
                errors.append('ui.json must be a JSON object')
            else:
                translated = 0
                for key, val in ui.items():
                    if not isinstance(val, str):
                        errors.append(f'ui.json[{key!r}] must be a string')
                        continue
                    if key not in ref_ui:
                        warnings.append(f'ui.json has unknown key {key!r}')
                        continue
                    if val.strip():
                        translated += 1
                        want = placeholders(ref_ui[key])
                        got = placeholders(val)
                        if want != got:
                            errors.append(f'ui.json[{key!r}] placeholder mismatch: expected {sorted(want)}, got {sorted(got)}')
                pct = 100.0 * translated / max(1, len(ref_ui))
                stats['ui'] = f'{translated}/{len(ref_ui)} ({pct:.1f}%)'
        except Exception as exc:
            errors.append(f'Invalid ui.json: {exc}')
    else:
        warnings.append('No ui.json present (interface will use English fallback)')
        stats['ui'] = f'0/{len(ref_ui)} (0.0%)'

    cards_path = locale_dir / 'cards.json'
    if cards_path.is_file():
        try:
            cards = json.loads(cards_path.read_text(encoding='utf-8'))
            if not isinstance(cards, dict):
                errors.append('cards.json must be a JSON object')
            else:
                translated = 0
                for slug, val in cards.items():
                    if not isinstance(val, str):
                        errors.append(f'cards.json[{slug!r}] must be a string')
                        continue
                    if slug in ref_cards and val.strip():
                        translated += 1
                pct = 100.0 * translated / max(1, len(ref_cards))
                stats['cards'] = f'{translated}/{len(ref_cards)} ({pct:.1f}%)'
        except Exception as exc:
            errors.append(f'Invalid cards.json: {exc}')
    else:
        stats['cards'] = f'0/{len(ref_cards)} (0.0%, optional)'

    rules_path = locale_dir / 'rules.json'
    if rules_path.is_file():
        try:
            rules = json.loads(rules_path.read_text(encoding='utf-8'))
            if not isinstance(rules, dict):
                errors.append('rules.json must be a JSON object')
            else:
                for section in ('pages', 'trades', 'demos'):
                    if section not in rules:
                        errors.append(f'rules.json missing required key "{section}"')
                ref_page_ids = [p['id'] for p in ref_rules.get('pages', [])]
                got_page_ids = [p.get('id') for p in rules.get('pages', []) if isinstance(p, dict)]
                missing_pages = [pid for pid in ref_page_ids if pid not in got_page_ids]
                if missing_pages:
                    errors.append(f'rules.json missing page ids: {missing_pages}')
                if len(rules.get('trades', [])) != len(ref_rules.get('trades', [])):
                    errors.append(f'rules.json must have {len(ref_rules.get("trades", []))} trade entries')
                stats['rules'] = 'present'
        except Exception as exc:
            errors.append(f'Invalid rules.json: {exc}')
    else:
        stats['rules'] = 'using English fallback (optional)'

    return errors, warnings, stats


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='*', help='Locale folders to validate (default: all under TesseraUI/locale)')
    args = parser.parse_args()

    mod = load_template_module()
    expected = mod.build_english_files(ROOT)
    ref_ui = json.loads(expected['ui.json'])
    ref_cards = json.loads(expected['cards.json'])
    ref_rules = json.loads((ROOT / 'TesseraUI' / 'rules.json').read_text(encoding='utf-8'))

    targets = [Path(p) for p in args.paths] if args.paths else sorted(
        p for p in (ROOT / 'TesseraUI' / 'locale').iterdir() if p.is_dir()
    )
    if not targets:
        print('No locale directories found.', file=sys.stderr)
        return 1

    failed = False
    for target in targets:
        errors, warnings, stats = validate_locale_dir(target, ref_ui, ref_cards, ref_rules)
        print(f'Locale {target.name}: ui={stats.get("ui", "?")} | cards={stats.get("cards", "?")} | rules={stats.get("rules", "?")}')
        for w in warnings:
            print(f'  WARN: {w}')
        for e in errors:
            print(f'  ERROR: {e}', file=sys.stderr)
        if errors:
            failed = True
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
