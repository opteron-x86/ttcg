#!/usr/bin/env python3
"""Generate or check the English reference locale in TesseraUI/locale/en/."""
from pathlib import Path
import argparse
import json
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
LOCALE_EN = ROOT / 'TesseraUI' / 'locale' / 'en'

RULE_NAMES = [
    'Open', 'Three Open', 'Same', 'Same Wall', 'Plus', 'Reverse', 'Fallen Ace',
    'Affinity', 'Legion', 'Decimation', 'Order', 'Chaos', 'Swap', 'Sudden Death',
    'Ascension', 'Descension', 'Dominion', 'Combo', 'Vanguard', 'Casual',
]
TRADE_NAMES = ['None', 'One', 'Diff', 'Direct', 'All']
RARITY_NAMES = ['Common', 'Rare', 'Epic', 'Legendary']
AFFINITY_NAMES = ['Neutral', 'Strength', 'Intelligence', 'Willpower', 'Agility', 'Endurance']
HOLD_NAMES = [
    'Whiterun', 'Falkreath', 'Haafingar', 'Hjaalmarch', 'The Pale',
    'The Rift', 'Winterhold', 'Eastmarch', 'The Reach', 'Solstheim',
    'Travellers', 'Elsewhere',
]
SKILL_NAMES = ['Beginner', 'Learner', 'Regular', 'Experienced', 'Expert', 'Master', 'Child']
CIRCUIT_NAMES = ['Regular', 'Invitational', 'Masters']
REPUTATION_TITLES = ['Unknown', 'Newcomer', 'Recognized', 'Respected', 'Renowned', 'Famous']

CALL_PATTERN = re.compile(
    r'(?<![A-Za-z0-9_])(?:tr|trc|trs|trFmt|backendLocale\.tr|backendLocale\.fmt)\s*\(\s*'
    r'"([^"]+)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)',
    re.S,
)
STRING_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')


def slug(text: str) -> str:
    out, dash = [], False
    for ch in text:
        if ch.isalnum() and ch.isascii():
            out.append(ch.lower())
            dash = False
        elif out and not dash:
            out.append('-')
            dash = True
    while out and out[-1] == '-':
        out.pop()
    return ''.join(out)


def decode_cpp_string(raw: str) -> str:
    parts = [json.loads(f'"{m.group(1)}"') for m in STRING_LITERAL.finditer(raw)]
    return ''.join(parts)


def extract_code_strings(root: Path = ROOT) -> dict[str, str]:
    found: dict[str, str] = {}
    sources = sorted((root / 'native' / 'src').glob('*.cpp')) + sorted((root / 'src').glob('*.cpp'))
    for path in sources:
        text = path.read_text(encoding='utf-8')
        for match in CALL_PATTERN.finditer(text):
            key = match.group(1)
            value = decode_cpp_string(match.group(2))
            if key in found and found[key] != value:
                raise ValueError(f'Conflicting English fallback for {key!r} in {path}: {found[key]!r} vs {value!r}')
            found[key] = value
    return found


def domain_strings(root: Path = ROOT) -> dict[str, str]:
    groups_doc = json.loads((root / 'data' / 'creature-groups.json').read_text(encoding='utf-8'))
    groups = [g['name'] for g in groups_doc['groups']]
    out: dict[str, str] = {}
    for prefix, items in (
        ('rule.', RULE_NAMES),
        ('trade.', TRADE_NAMES),
        ('rarity.', RARITY_NAMES),
        ('affinity.', AFFINITY_NAMES),
        ('group.', groups),
        ('hold.', HOLD_NAMES),
        ('skill.', SKILL_NAMES),
        ('circuit.', CIRCUIT_NAMES),
        ('reputation.', REPUTATION_TITLES),
    ):
        for name in items:
            out[prefix + slug(name)] = name
    return out


def build_english_files(root: Path = ROOT) -> dict[str, str]:
    ui = domain_strings(root)
    ui.update(extract_code_strings(root))
    ui = dict(sorted(ui.items()))

    cards_doc = json.loads((root / 'data' / 'cards.json').read_text(encoding='utf-8'))
    cards = {card['id']: card['name'] for card in cards_doc['cards']}

    meta = {
        'code': 'en',
        'name': 'English',
        'nativeName': 'English',
    }
    return {
        'meta.json': json.dumps(meta, indent=2, ensure_ascii=False) + '\n',
        'ui.json': json.dumps(ui, indent=2, ensure_ascii=False) + '\n',
        'cards.json': json.dumps(cards, indent=2, ensure_ascii=False) + '\n',
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Fail if TesseraUI/locale/en is out of date')
    args = parser.parse_args()

    expected = build_english_files(ROOT)
    if args.check:
        stale = []
        for name, content in expected.items():
            path = LOCALE_EN / name
            if not path.is_file() or path.read_text(encoding='utf-8') != content:
                stale.append(str(path.relative_to(ROOT)))
        if stale:
            print('English locale template is out of date: ' + ', '.join(stale), file=sys.stderr)
            print('Run: python3 tools/build-locale-template.py', file=sys.stderr)
            return 1
        print(f'English locale template OK ({len(json.loads(expected["ui.json"]))} UI keys, '
              f'{len(json.loads(expected["cards.json"]))} cards)')
        return 0

    LOCALE_EN.mkdir(parents=True, exist_ok=True)
    for name, content in expected.items():
        (LOCALE_EN / name).write_text(content, encoding='utf-8', newline='\n')
    print(f'Wrote {LOCALE_EN.relative_to(ROOT)}: {len(json.loads(expected["ui.json"]))} UI keys, '
          f'{len(json.loads(expected["cards.json"]))} cards')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
