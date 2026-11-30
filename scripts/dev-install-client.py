#!/usr/bin/env python3
"""Build the client DLLs locally and install them into a Riff Racer folder.

This is the fast iteration loop: it skips packaging, signing, fonts and the
server bundle. Every replaced file is backed up content-addressed under
.bak/versions so the previous build can always be restored.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
DIAGNOSTIC_CLIENT_HASH = '2ef0e30c3bb8903c15f43772a8ec32fe65da1c0dda663dda009388fa4717cfe9'
DEFAULTS = (
    Path.home()/'.local/share/Steam/steamapps/common/Riff Racer',
    Path.home()/'.steam/steam/steamapps/common/Riff Racer',
    Path.home()/'Games/sources/steam/Riff Racer',
)


def steam_libraries():
    libraries = []
    for vdf in (Path.home()/'.local/share/Steam/steamapps/libraryfolders.vdf',
                Path.home()/'.steam/steam/steamapps/libraryfolders.vdf'):
        try:
            text = vdf.read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        for match in re.finditer(r'"path"\s+"([^"]+)"', text):
            libraries.append(Path(match.group(1))/'steamapps/common/Riff Racer')
    return libraries


def find_game(explicit):
    candidates = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    if os.environ.get('RERIFF_GAME'):
        candidates.append(Path(os.environ['RERIFF_GAME']).expanduser())
    candidates.extend(steam_libraries())
    candidates.extend(DEFAULTS)
    cwd = Path.cwd().resolve()
    for parent in (cwd, *cwd.parents):
        candidates.append(parent)
    seen = set()
    for candidate in candidates:
        try:
            resolved = candidate.resolve()
        except OSError:
            continue
        if resolved in seen:
            continue
        seen.add(resolved)
        if (resolved/'Game.exe').is_file():
            return resolved
    raise SystemExit('Could not find a Riff Racer folder; pass --game /path/to/Riff Racer')


def traces_enabled(game):
    try:
        text = (game/'client.ini').read_text(encoding='utf-8-sig', errors='replace')
    except OSError:
        return False
    for line in text.splitlines():
        key, _, value = line.partition('=')
        if key.strip().lower() in ('trace_sections', 'trace_tempo'):
            if value.strip().lower() in ('1', 'true', 'yes', 'on'):
                return True
    return False


def game_running(game):
    for entry in Path('/proc').iterdir():
        if not entry.name.isdigit():
            continue
        try:
            cwd = (entry/'cwd').resolve()
            cmdline = (entry/'cmdline').read_bytes().replace(b'\0', b' ').decode('utf-8', 'replace')
        except (OSError, ValueError):
            continue
        if cwd == game and 'Game.exe' in cmdline:
            return True
    return False


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def backup(game, source):
    target = game/'.bak/versions'/f'{digest(source)}-{source.name}'
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists():
        shutil.copy2(source, target)
    return target


def run(command, **kwargs):
    print('+', ' '.join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True, cwd=ROOT, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, help='Riff Racer folder (auto-detected by default)')
    parser.add_argument('--component', choices=('notify', 'clientconfig', 'both'), default='both')
    parser.add_argument('--release', action='store_true', help='Use release branding instead of development')
    parser.add_argument('--zig', default=os.environ.get('ZIG', 'zig'))
    parser.add_argument('--dotnet', default='dotnet')
    parser.add_argument('--output-dir', type=Path, default=ROOT/'build/dev-client')
    parser.add_argument('--no-install', action='store_true', help='Build only; leave the game untouched')
    parser.add_argument('--force', action='store_true', help='Install even if Game.exe appears to be running')
    args = parser.parse_args()

    game = find_game(args.game)
    output = args.output_dir if args.output_dir.is_absolute() else ROOT/args.output_dir
    output.mkdir(parents=True, exist_ok=True)
    print('Game:', game)
    print('Output:', output)

    built = []
    if args.component in ('notify', 'both'):
        command = [sys.executable, str(ROOT/'scripts/build-windows-launcher.py'),
                   '--zig', args.zig, '--component', 'client', '--output-dir', str(output)]
        command.append('--release' if args.release else '--development')
        run(command)
        built.append(output/'ReRiff.Notify.dll')
    if args.component in ('clientconfig', 'both'):
        run([args.dotnet, 'build', 'ClientConfig/ClientConfig.csproj', '-c', 'Release', '-o', str(output)])
        built.append(output/'ReRiff.ClientConfig.dll')

    missing = [path for path in built if not path.is_file()]
    if missing:
        raise SystemExit('Build did not produce: '+', '.join(str(path) for path in missing))

    print()
    for path in built:
        print(f'{path.name}: {digest(path)}')

    if args.no_install:
        print('Build only; not installed.')
        return

    if not args.force and game_running(game):
        raise SystemExit('Game.exe appears to be running; close it or use --force.')

    if not args.force and args.component in ('clientconfig', 'both'):
        current = game/'ReRiff.ClientConfig.dll'
        if traces_enabled(game) or (current.is_file() and digest(current) == DIAGNOSTIC_CLIENT_HASH):
            raise SystemExit('Refusing to replace the analysis-dump ReRiff.ClientConfig.dll; '//
                             'use --component notify to keep the diagnostic helper, or --force.')

    for source in built:
        target = game/source.name
        saved = backup(game, target) if target.is_file() else None
        shutil.copy2(source, target)
        target.chmod(0o755 if target.name == 'ReRiff.Notify.dll' else 0o644)
        print(f'Installed {target.name} ({digest(target)})')
        if saved:
            print(f'  previous: {saved}')
    print()
    print('Trace: tail -f', game/'logs/ReRiff-game.log')


if __name__ == '__main__':
    main()
