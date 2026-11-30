#!/usr/bin/env python3
"""RE5 shell law (S106 P7, HP5).

What:       scans a source tree for every direct whole-Scene settings
            assignment and requires scene_settingsReplaced() within the next
            four lines, and requires the Scene 17 builder's *dst = *src; to
            notify SCENE_BACKGROUND_INDEX.
Why:        a bulk writer that copies settings wholesale bypasses the
            per-byte setter, so the generator engine would keep a stale row.
            The law is textual because the writers are cold paths.
Inputs:     a repository root (its Core/ tree is scanned).
Outputs:    one line per violation; exit 1 on any.
Accessors:  make -C tools/dsp_test scene_replaced.
Affiliates: Core/Bank/Scene/SceneData.c (scene_settingsReplaced).
"""
import os
import sys

def lines(path):
    with open(path) as f:
        return f.readlines()

def scan(root):
    bad = []
    for base, _dirs, files in os.walk(os.path.join(root, 'Core')):
        for name in files:
            if not name.endswith('.c'):
                continue
            path = os.path.join(base, name)
            text = lines(path)
            for i, line in enumerate(text):
                stripped = line.strip()
                if stripped.startswith('*') or stripped.startswith('/*'):
                    continue
                if ('->settings = ' in line) or line.lstrip().startswith('.settings = '):
                    window = ''.join(text[i + 1:i + 5])
                    if 'scene_settingsReplaced(' not in window:
                        bad.append('%s:%d: whole-Scene settings assignment without scene_settingsReplaced()' % (path, i + 1))
                if stripped == '*dst = *src;':
                    window = ''.join(text[i + 1:i + 5])
                    if 'scene_settingsReplaced(SCENE_BACKGROUND_INDEX)' not in window:
                        bad.append('%s:%d: Scene 17 *dst = *src; without scene_settingsReplaced(SCENE_BACKGROUND_INDEX)' % (path, i + 1))
    return bad

def main():
    root = sys.argv[1] if len(sys.argv) > 1 else '..'
    bad = scan(root)
    for b in bad:
        print('FAIL:', b)
    if bad:
        print('scene_replaced: %d violation(s)' % len(bad))
        return 1
    print('scene_replaced: every whole-Scene writer notifies (SR-1, SR-2)')
    return 0

if __name__ == '__main__':
    sys.exit(main())

