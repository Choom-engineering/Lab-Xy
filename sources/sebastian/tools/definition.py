"""Write definition.json: Sebastian's sixteen OP-XY controls and its factory sounds.

    python tools/definition.py

The plugin has about seventy parameters; the OP-XY gives a synth two pages of
four encoders and a Shift row under each, sixteen in all. The factory sounds
come from the plugin's own preset list (tools/plugin/presets.txt, copied from the
VST source), each converted to these sixteen controls. Effects, chords, the
arpeggiator and the amp envelope are the OP-XY's own.
"""
import json, math, pathlib, re

ROOT = pathlib.Path(__file__).resolve().parent.parent
WAVES = ['sine', 'tri', 'saw', 'square', 'pls 25', 'pls 12', 'dual saw', 'organ',
         'vowel a', 'vowel o', 'bell', 'hollow', 'buzz', 'metal', 'grain', 'glass']
SHAPES = ['saw', 'pulse', 'tri', 'noise']
SEMIS = [f'{s:+d}' if s else '0' for s in range(-24, 25)]
DEF = {'dds1Wave': 2, 'dds1Morph': 0, 'vcfCutoff': 8000, 'vcfRes': 0.1, 'binDetune': 0.3, 'drift': 0.25,
       'vcfEnvAmt': 0.4, 'dds2Level': 0, 'dds1Super': 0, 'dds1SuperDetune': 0.35, 'dds2Shape': 0,
       'dds2Coarse': 0, 'dds2Octave': 0, 'ringMod': 0, 'xmodDepth': 0, 'env1A': 0.01, 'env1D': 0.4, 'vcfSat': 0.2,
       'binaural': 1}

lin = lambda lo=0, hi=1: {'kind': 'linear', 'minimum': lo, 'maximum': hi}
expo = lambda lo, hi: {'kind': 'exponential', 'minimum': lo, 'maximum': hi}
enum = lambda labels: {'kind': 'enum', 'labels': labels}
def P(id, label, mapping, display, control=None):
    p = {'id': id, 'label': label}
    if control is not None: p['control'] = control
    p.update({'default': 0, 'mapping': mapping, 'display': display})
    return p

enum_x = lambda i, n: (i + 0.5) / n
ex = lambda v, lo, hi: math.log(max(lo, min(hi, v)) / lo) / math.log(hi / lo)
c01 = lambda v: max(0.0, min(1.0, v))

# Each control: definition entry and how a plugin sound gives its value.
PAGE = [
    (P('wave', 'Wave', enum(WAVES), 'enum'), lambda s: enum_x(int(s['dds1Wave']), 16)),
    (P('morph', 'Morph', lin(), 'percent'), lambda s: c01(s['dds1Morph'])),
    (P('cutoff', 'Cutoff', expo(20, 18000), 'ratio'), lambda s: ex(s['vcfCutoff'], 20, 18000)),
    (P('reso', 'Reso', lin(0, 1.1), 'percent'), lambda s: c01(s['vcfRes'] / 1.1)),
    (P('detune', 'Binaural', lin(0, 12), 'percent', 0), lambda s: c01(s['binDetune']) if s['binaural'] else 0.0),
    (P('drift', 'Drift', lin(), 'percent', 1), lambda s: c01(s['drift'])),
    (P('envamt', 'Env Amt', lin(-1, 1), 'bipolar', 2), lambda s: c01((s['vcfEnvAmt'] + 1) / 2)),
    (P('osc2', 'Osc 2', lin(), 'percent', 3), lambda s: c01(s['dds2Level'])),
]
SHIFT = [
    (P('super', 'Super', lin(), 'percent'), lambda s: max(0.05, c01(s['dds1SuperDetune'])) if s['dds1Super'] else 0.0),
    (P('shape2', 'Shape 2', enum(SHAPES), 'enum'), lambda s: enum_x(int(s['dds2Shape']), 4)),
    (P('tune2', 'Tune 2', enum(SEMIS), 'enum'),
     lambda s: enum_x(max(-24, min(24, int(round(12 * s['dds2Octave'] + s['dds2Coarse'])))) + 24, 49)),
    (P('ring', 'Ring', lin(), 'percent'), lambda s: c01(s['ringMod'])),
    (P('xmod', 'XMod', lin(), 'percent'), lambda s: c01(s['xmodDepth'])),
    (P('attack', 'F Attack', expo(0.001, 10), 'duration'), lambda s: ex(s['env1A'], 0.001, 10)),
    (P('decay', 'F Decay', expo(0.001, 10), 'duration'), lambda s: ex(s['env1D'], 0.001, 10)),
    (P('sat', 'Drive', lin(), 'percent'), lambda s: c01(s['vcfSat'])),
]

def plugin_presets():
    text = (ROOT / 'tools/plugin/presets.txt').read_text()
    out = []
    for m in re.finditer(r'\{\s*"([^"]+)",\s*\{(.*?)\}\s*\}', text, re.S):
        vals = dict((k, float(v.rstrip('f'))) for k, v in re.findall(r'\{\s*"(\w+)",\s*(-?[\d.]+f?)\s*\}', m.group(2)))
        out.append((m.group(1), vals))
    return out

def main():
    r4 = lambda v: round(v, 4)
    page = [dict(d, default=r4(f(DEF))) for d, f in PAGE]
    shift = [dict(d, default=r4(f(DEF))) for d, f in SHIFT]
    presets = {}
    for name, vals in plugin_presets():
        s = dict(DEF); s.update(vals)
        presets[name.lower() if name == 'INIT' else name.title()] = \
            {d['id']: r4(f(s)) for d, f in PAGE + SHIFT}
    d = {'schema': 1, 'id': 'sebastian', 'name': 'Sebastian', 'press': 'page',
         'parameters': page, 'shift': shift, 'presets': presets,
         'resources': json.loads((ROOT / 'tools/resources.json').read_text())}
    (ROOT / 'definition.json').write_text(json.dumps(d, indent=2) + '\n')
    print(len(presets), 'presets:', ', '.join(presets))

if __name__ == '__main__':
    main()
