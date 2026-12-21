#!/usr/bin/env python3
"""Thirty-second reception comparison; stops the receiver when finished.

This does not switch off or cool the external VTX. Power it off separately.
Run with the local web service already running and a usable frequency selected.
"""
import argparse
import json
from pathlib import Path
import statistics
import time
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8167)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    headers = {'Cookie': 'vrx_session=' + (root / 'artifacts/session-token').read_text().strip(),
               'X-VRX-Request': '1', 'Content-Type': 'application/json'}
    base = f'http://127.0.0.1:{args.port}'

    def request(path, data=None):
        return urllib.request.urlopen(urllib.request.Request(
            base + path, data=None if data is None else json.dumps(data).encode(),
            headers=headers), timeout=5)

    def api(path, data=None):
        with request('/api/' + path, data) as response:
            return json.load(response)

    original = api('status')['config']
    output = root / 'artifacts' / time.strftime('short-check-%Y%m%d-%H%M%S')
    output.mkdir(parents=True, exist_ok=False)
    results = {}
    print('Single / Best / MRC: about 30 seconds. Power off the VTX yourself afterward.', flush=True)
    try:
        for mode, name in ((0, 'single'), (2, 'best'), (3, 'mrc')):
            api('start', dict(original, diversity=mode, rate=40))
            time.sleep(2)
            rows = []
            for _ in range(8):
                rows.append(api('status'))
                time.sleep(1)
            first, last = rows[0], rows[-1]
            delta = lambda key: last.get(key, 0) - first.get(key, 0)
            received = delta('samples')
            lost = delta('known_lost_samples')
            summary = {'decoder_fps': statistics.median(s.get('decoder_fps', 0) for s in rows),
                       'jpeg_fps': statistics.median(s.get('jpeg_fps', 0) for s in rows),
                       'iq_queue_ms': statistics.median(s.get('iq_queue_ms', 0) for s in rows),
                       'recoveries': delta('recoveries'), 'known_lost_samples': lost,
                       'received_iq_samples': received,
                       'lost_to_received_percent': 100 * lost * (2 if mode == 0 else 4) / received if received else None}
            results[name] = {'summary': summary, 'rows': rows}
            (output / 'results.json').write_text(json.dumps(results, indent=2))
            print(name, json.dumps(summary), flush=True)
            try:
                with request('/snapshot.jpg') as response:
                    (output / (name + '.jpg')).write_bytes(response.read())
            except Exception as error:
                print('Snapshot unavailable:', type(error).__name__, flush=True)
    finally:
        api('stop', {})
        print('Receiver stopped. Power off the VTX. Results:', output, flush=True)


if __name__ == '__main__':
    main()
