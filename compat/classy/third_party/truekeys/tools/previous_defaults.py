#!/usr/bin/env python3
"""Writes every earlier default truekeys.ini (from git history) to config/previous/.

The ini upgrade (patcher/ini_upgrade.py) finds which default a user's file started from among these,
to tell the user's own changes from defaults that changed since. Run it after committing a change to
config/truekeys.ini, so the next release knows the one before it.

  tools/previous_defaults.py
"""
import os, subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'config', 'previous')


def git(*args):
    return subprocess.run(['git', '-C', ROOT, *args], check=True, capture_output=True).stdout


def main():
    current = open(os.path.join(ROOT, 'config', 'truekeys.ini'), 'rb').read()
    commits = git('log', '--format=%h', '--follow', '--', 'config/truekeys.ini').decode().split()
    os.makedirs(OUT, exist_ok=True)
    seen, written = set(), 0
    for n, sha in enumerate(reversed(commits), 1):
        try:
            text = git('show', f'{sha}:config/truekeys.ini')
        except subprocess.CalledProcessError:
            continue
        if text == current or text in seen:
            continue
        seen.add(text)
        path = os.path.join(OUT, f'{n:03d}-{sha}.ini')
        if not os.path.exists(path):
            open(path, 'wb').write(text)
            written += 1
    print(f'{OUT}: {len(seen)} earlier defaults ({written} new)')


if __name__ == '__main__':
    main()
