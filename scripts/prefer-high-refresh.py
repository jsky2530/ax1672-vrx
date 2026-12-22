#!/usr/bin/env python3
"""Prefer an advertised <=240 Hz mode at the current resolution on one display."""
import json
import subprocess

try:
    result = subprocess.run(['wlr-randr', '--json'], capture_output=True, text=True, timeout=3, check=True)
    outputs = [o for o in json.loads(result.stdout) if o.get('enabled')]
    if len(outputs) == 1:
        output = outputs[0]
        current = next((m for m in output['modes'] if m.get('current')), None)
        if current:
            modes = [m for m in output['modes'] if m['width'] == current['width'] and
                     m['height'] == current['height'] and 0 < m['refresh'] <= 240.01]
            best = max(modes, key=lambda m: m['refresh'], default=current)
            if best['refresh'] > current['refresh'] + 0.1:
                mode = f"{best['width']}x{best['height']}@{best['refresh']:.6f}Hz"
                subprocess.run(['wlr-randr', '--output', output['name'], '--mode', mode], check=True, timeout=5)
                print('Display mode:', mode, flush=True)
except (OSError, subprocess.SubprocessError, ValueError, KeyError, TypeError):
    print('Display mode unchanged; configure refresh rate in desktop settings if needed.', flush=True)
