#!/usr/bin/env python3
"""Run the viewer on a temporary Linux VT and restore the desktop on exit.

Only VT switching/session supervision runs as root. The viewer runs as the
original sudo user, never as root. No display manager or desktop is stopped.
"""
import fcntl
import json
import os
from pathlib import Path
import pwd
import re
import signal
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
LOCK = '/run/ax1672-vrx-direct.lock'


def child():
    if os.geteuid() == 0:
        raise RuntimeError('The rendering process must not run as root.')
    log = Path(sys.argv[2])
    env = os.environ.copy()
    env.pop('DISPLAY', None)
    env.pop('WAYLAND_DISPLAY', None)
    env.update(SDL_VIDEODRIVER='kmsdrm', SDL_VIDEO_DOUBLE_BUFFER='1', VRX_HIGH_REFRESH='0')
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open('w') as output:
        result = subprocess.run([str(ROOT / 'scripts/run-native.sh'), *sys.argv[3:]],
                                cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                stdout=output, stderr=output)
    return result.returncode


def viewer_pids(uid):
    result = subprocess.run(['pgrep', '-u', str(uid), '-x', 'ax1672_viewer'],
                            capture_output=True, text=True)
    return [int(p) for p in result.stdout.split()]


def stop_viewers(uid):
    pids = viewer_pids(uid)
    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline and set(viewer_pids(uid)) & set(pids):
        time.sleep(.1)
    for pid in set(viewer_pids(uid)) & set(pids):
        try:
            os.kill(pid, signal.SIGKILL)
        except ProcessLookupError:
            pass


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--child':
        return child()
    if '--help' in sys.argv:
        print('sudo python3 scripts/direct-kms-session.py [viewer options]\n'
              'Use --stop to stop a running direct session and return to the desktop.')
        return 0
    if os.geteuid() != 0 or not os.environ.get('SUDO_USER'):
        raise RuntimeError('Launch through scripts/run-direct.sh (sudo is required for VT switching).')
    user = pwd.getpwnam(os.environ['SUDO_USER'])
    if user.pw_uid == 0:
        raise RuntimeError('An ordinary desktop user is required.')
    fd = os.open(LOCK, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        owner = os.read(fd, 64).decode().strip()
        if sys.argv[1:] == ['--stop'] and owner == str(user.pw_uid):
            stop_viewers(user.pw_uid)
            return 0
        raise RuntimeError('A direct session is already running.')
    if sys.argv[1:] == ['--stop']:
        print('No direct session is running.')
        return 0
    os.ftruncate(fd, 0)
    os.write(fd, str(user.pw_uid).encode())
    connected = [p for p in Path('/sys/class/drm').glob('card*-*/status')
                 if p.read_text().strip() == 'connected']
    if len(connected) != 1:
        raise RuntimeError('Direct mode currently requires exactly one connected monitor.')
    card = re.match(r'card(\d+)-', connected[0].parent.name).group(1)
    previous_vt = subprocess.check_output(['fgconsole'], text=True).strip()
    if not previous_vt.isdigit():
        raise RuntimeError('Cannot determine the desktop VT; leaving it unchanged.')
    env = os.environ.copy()
    env.update(SDL_KMSDRM_DEVICE_INDEX=card, XDG_RUNTIME_DIR=f'/run/user/{user.pw_uid}')
    user_cmd = ['runuser', '-u', user.pw_name, '--']
    # Read/restore display configuration as the desktop user, with a fixed argv.
    desktop_cmd = user_cmd + ['env', f'XDG_RUNTIME_DIR=/run/user/{user.pw_uid}',
                             'WAYLAND_DISPLAY=wayland-0', f'DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/{user.pw_uid}/bus']
    try:
        subprocess.run(desktop_cmd + ['gdbus', 'call', '--session', '--dest', 'sm.puri.OSK0', '--object-path', '/sm/puri/OSK0', '--method', 'sm.puri.OSK0.SetVisible', 'false'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=3)
    except (OSError, subprocess.SubprocessError):
        pass
    modes = []
    try:
        state = subprocess.run(desktop_cmd + ['wlr-randr', '--json'],
                               capture_output=True, text=True, check=True, timeout=3)
        for output in json.loads(state.stdout):
            if output.get('enabled'):
                mode = next((m for m in output['modes'] if m.get('current')), None)
                if mode:
                    modes.append((output['name'], f"{mode['width']}x{mode['height']}@{mode['refresh']:.6f}Hz"))
    except (OSError, subprocess.SubprocessError, ValueError, KeyError):
        pass
    stop_viewers(user.pw_uid)
    log = ROOT / 'logs' / time.strftime('direct-kms-%Y%m%d-%H%M%S.log')
    console = None
    def interrupted(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, interrupted)
    signal.signal(signal.SIGINT, interrupted)
    signal.signal(signal.SIGHUP, interrupted)
    signal.signal(signal.SIGQUIT, interrupted)
    result = 1
    try:
        command = ['openvt', '-s', '-w', '--', *user_cmd, '/usr/bin/python3',
                   str(Path(__file__).resolve()), '--child', str(log), *sys.argv[1:]]
        print('Opening direct display. Exit the viewer to return to desktop. Log:', log, flush=True)
        console = subprocess.Popen(command, env=env)
        start = time.time()
        while console.poll() is None:
            time.sleep(.25)
            # Every normal UI iteration reports at least once a second, even
            # without RF. Recover a stalled GUI/USB-control operation safely.
            latest = log.stat().st_mtime if log.exists() else start
            if time.time() - max(latest, start) > 20:
                print('Viewer heartbeat stalled; returning to desktop.', flush=True)
                stop_viewers(user.pw_uid)
                break
        if console.poll() is not None:
            result = console.returncode
    finally:
        if console and console.poll() is None:
            stop_viewers(user.pw_uid)
            try:
                console.wait(timeout=3)
            except subprocess.TimeoutExpired:
                console.terminate()
                try:
                    console.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    console.kill()
                    console.wait()
        subprocess.run(['chvt', previous_vt], check=True, timeout=5)
        time.sleep(.3)
        for name, mode in modes:
            subprocess.run(desktop_cmd + ['wlr-randr', '--output', name, '--mode', mode],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
        print('Returned to desktop VT', previous_vt, flush=True)
        os.close(fd)
    return result


if __name__ == '__main__':
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
    except Exception as error:
        print('Direct display:', error, file=sys.stderr)
        sys.exit(1)
