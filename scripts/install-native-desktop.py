#!/usr/bin/env python3
"""Install the native viewer shortcut for the current desktop user."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
launcher = str(root / 'scripts/run-native.sh')
escaped = launcher.replace('\\', '\\\\').replace('"', '\\"').replace('`', '\\`').replace('$', '\\$').replace('%', '%%')
entry = ('[Desktop Entry]\nType=Application\nName=AX1672 Native Monitor\n'
         'Comment=Direct GPU FPV monitor\n'
         f'Exec="{escaped}"\nTerminal=true\nIcon=video-display\nCategories=AudioVideo;Video;\n')
apps = Path.home() / '.local/share/applications'
apps.mkdir(parents=True, exist_ok=True)
destinations = [apps]
try:
    desktop = Path(subprocess.check_output(['xdg-user-dir', 'DESKTOP'], text=True).strip())
except (FileNotFoundError, subprocess.CalledProcessError):
    desktop = Path.home() / 'Desktop'
if desktop.is_dir() and desktop != Path.home():
    destinations.append(desktop)
for directory in destinations:
    file = directory / 'ax1672-native.desktop'
    file.write_text(entry)
    file.chmod(0o755)
    print(file)
    direct = directory / 'ax1672-direct.desktop'
    direct.write_text(entry.replace('AX1672 Native Monitor', 'AX1672 Direct HDMI').replace('Direct GPU FPV monitor', 'Direct KMS display; returns to desktop on exit').replace('run-native.sh', 'run-direct.sh'))
    direct.chmod(0o755)
    print(direct)
    if (root / 'build/front-buffer/ax1672_viewer').is_file():
        front = directory / 'ax1672-front-buffer.desktop'
        front.write_text(entry.replace('AX1672 Native Monitor', 'AX1672 Front Buffer HDMI')
                         .replace('Direct GPU FPV monitor', 'Persistent DRM scanout; experimental low latency')
                         .replace('run-native.sh"', 'run-direct.sh" --front-buffer'))
        front.chmod(0o755)
        print(front)
