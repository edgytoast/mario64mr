#!/usr/bin/env python3
"""Prints unity_scenery.inc.h's generated part (its courses' pieces, trees and water) from an sm64ex tree:
    python3 gen_scenery.py <sm64ex> castle_grounds,castle_courtyard,bob,wf,jrb,ccm,lll,ssl,sl,ttm,thi"""
import re, sys, glob
root, levels = sys.argv[1], sys.argv[2].split(',')
presets, presets_beh = {}, {}
for m in re.finditer(r'\{(0x[0-9A-Fa-f]+),\s*\w+\s*,\s*\w+,\s*(\w+),\s*(\w+)\}', open(f'{root}/include/special_presets.h').read()):
    presets[int(m.group(1), 16)] = m.group(2); presets_beh[int(m.group(1), 16)] = m.group(3)
names, n = {}, -1
enum = open(f'{root}/include/special_preset_names.h').read()
for m in re.finditer(r'^\s*(special_\w+)\s*(?:=\s*(0x[0-9A-Fa-f]+|\d+))?\s*,', enum, re.M):
    n = int(m.group(2), 0) if m.group(2) else n + 1
    names[m.group(1)] = n
geos = {}
for f in glob.glob(f'{root}/levels/*/**/geo.inc.c', recursive=True) + [f'{root}/actors/tree/geo.inc.c']:
    for m in re.finditer(r'const GeoLayout (\w+)\[\] = \{(.*?)\n\};', open(f).read(), re.S):
        geos[m.group(1)] = m.group(2)
def lists(body):
    out, depth, ranged = [], 0, []
    pending = None
    for line in body.splitlines():
        line = line.strip()
        if line.startswith('GEO_RENDER_RANGE'):
            lo = int(re.search(r'\((-?\d+)', line).group(1)); pending = lo <= 0
        elif line.startswith('GEO_OPEN_NODE'):
            depth += 1; ranged.append(pending); pending = None
        elif line.startswith('GEO_CLOSE_NODE'):
            depth -= 1; ranged.pop()
        elif line.startswith('GEO_DISPLAY_LIST'):
            if False not in ranged:
                out.append(re.search(r'\((\w+),\s*(\w+)\)', line).groups())
        elif line.startswith('GEO_ASM'):
            m = re.search(r'\((\w+),\s*(geo_movtex_draw_\w+)\)', line)
            if m and False not in ranged: out.append(('FN', m.group(2), int(m.group(1), 0)))
        elif not line or line.startswith(('GEO_CULLING_RADIUS', 'GEO_END', '//')): pass
        else: raise SystemExit('unhandled ' + line)
    return out
externs, tables = set(), []
TREES = {'MODEL_TREE_17': 'bubbly_tree_geo', 'MODEL_TREE_18': 'spiky_tree_geo', 'MODEL_TREE_19': 'snow_tree_geo',
         'MODEL_TREE_1B': 'palm_tree_geo'}
TREE_IDS = {0x17: 'MODEL_TREE_17', 0x18: 'MODEL_TREE_18', 0x19: 'MODEL_TREE_19', 0x1B: 'MODEL_TREE_1B'}
ids = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'#define (MODEL_\w+)\s+(0x[0-9A-Fa-f]+)', open(f'{root}/include/model_ids.h').read())}
def entry(d):
    if d[0] == 'FN':
        fns.add(d[1]); return '{ -1, NULL, (GraphNodeFunc) %s, 0x%X }' % (d[1], d[2])
    externs.add(d[1]); return '{ %s, %s }' % d
fns = set()
FN_DRAWS = ('geo_movtex_draw_water_regions', 'geo_movtex_draw_nocolor', 'geo_movtex_draw_colored', 'geo_movtex_draw_colored_no_update', 'geo_movtex_draw_colored_2_no_update')
for l in levels:
    script = open(f'{root}/levels/{l}/script.c').read()
    models = dict(re.findall(r'LOAD_MODEL_FROM_GEO\((\w+),\s*(\w+)\)', script))
    area = re.search(r'AREA\(/\*index\*/ 1,(.*?)END_AREA', script, re.S).group(1)
    funcs = re.findall(r'JUMP_LINK\((script_func_local_\d+)\)', area)
    bodies = [area] + [re.search(r'%s\[\] = \{(.*?)\n\};' % f, script, re.S).group(1) for f in funcs]
    pieces = []
    for b in bodies:
        for m in re.finditer(r'OBJECT(?:_WITH_ACTS)?\(/\*model\*/\s*(MODEL_LEVEL_GEOMETRY_\w+),\s*/\*pos\*/\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*/\*angle\*/\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)', b):
            assert m.group(5) == '0' and m.group(7) == '0', m.group(0)
            pieces.append((m.group(1), [int(m.group(i)) for i in (2, 3, 4)], int(m.group(6))))
    col = open(f'{root}/levels/{l}/areas/1/collision.inc.c').read()
    for m in re.finditer(r'SPECIAL_OBJECT\w*\(/\*preset\*/\s*(\w+),\s*/\*pos\*/\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)(?:,\s*/\*yaw\*/\s*(-?\d+))?', col):
        model = presets.get(names.get(m.group(1), -1), '')
        if ids.get(model) in TREE_IDS and 'bhvTree' in presets_beh.get(names.get(m.group(1), -1), ''):
            model = TREE_IDS[ids[model]]
        if model.startswith('MODEL_LEVEL_GEOMETRY') or model in TREES:
            pieces.append((model, [int(m.group(i)) for i in (2, 3, 4)], round(((int(m.group(5) or 0) & 0xFF) << 8) * 360 / 65536)))
    rows = []
    for model, pos, yaw in pieces:
        dls = lists(geos[TREES.get(model) or models[model]])
        if not dls: continue
        for yw in ([yaw, yaw + 90] if model in TREES else [yaw]):
            rows.append('    { { %d, %d, %d }, %d, { %s } },' % (*pos, yw, ', '.join(entry(d) for d in dls)))
    # its water: the area's water boxes (as gEnvironmentRegions has them) and the draws its geo layout makes of it
    boxes = re.findall(r'COL_WATER_BOX\((-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\)', col)
    if boxes:
        tables.append('static s16 unity_scenery_water_%s[] = { %d, %s };' % (l, len(boxes), ', '.join(', '.join(b) for b in boxes)))
    geo = re.search(r'AREA\(/\*index\*/ 1,\s*(\w+)\)', script).group(1)
    draws = [d for d in re.findall(r'GEO_ASM\(\s*(\w+),\s*(\w+)\)', geos[geo]) if d[1] in FN_DRAWS]
    if draws:
        tables.append('static const struct UnitySceneryList unity_scenery_movtex_%s[] = {\n    %s,\n    { 0 },\n};' % (l, ',\n    '.join(entry(('FN', f, int(p, 0))) for p, f in draws)))
    print(l, 'water' if boxes else '', len(draws), file=sys.stderr)
    if rows:
        tables.append('static const struct UnitySceneryPiece unity_scenery_pieces_%s[] = {\n%s\n    { { 0 } },\n};' % (l, '\n'.join(rows)))
    print(l, len(rows), file=sys.stderr)
print('extern const Gfx ' + ', '.join('%s[]' % e for e in sorted(externs)) + ';')
print('\n'.join(tables))
