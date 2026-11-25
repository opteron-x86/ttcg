"""Verify the bundled English locale template and the translator validator."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]

# 1. Bundled English template must match C++ sources and data/cards.json.
subprocess.run([sys.executable, str(ROOT / 'tools/build-locale-template.py'), '--check'], check=True)
subprocess.run([sys.executable, str(ROOT / 'tools/validate-locale.py')], check=True)

# 2. Validator must reject broken placeholder mismatches in community packs.
with tempfile.TemporaryDirectory() as tmp:
    bad = Path(tmp) / 'xx'
    bad.mkdir()
    (bad / 'meta.json').write_text(json.dumps({'code': 'xx', 'name': 'Test', 'nativeName': 'Test'}), encoding='utf-8')
    (bad / 'ui.json').write_text(json.dumps({'deck.powerCap': 'Power {wrong} / {cap}'}), encoding='utf-8')
    res = subprocess.run([sys.executable, str(ROOT / 'tools/validate-locale.py'), str(bad)],
                         capture_output=True, text=True)
    assert res.returncode != 0, 'Validator should reject placeholder mismatch'
    assert 'placeholder mismatch' in res.stderr

print('Locale template and validator checks passed.')
