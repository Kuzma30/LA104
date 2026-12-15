#!/usr/bin/env python3
# decoders.json: the description of every sigrok protocol decoder (for the
# page: the list, channels, options, annotations, rows, stacking) without
# running Python in the browser.
#   python3 gen_meta.py <decoders dir> > decoders.json
import sys, os, json, importlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sigrokdecode  # noqa: E402  (the shim, imported by the decoders)

ddir = sys.argv[1]
sys.path.insert(0, ddir)
NOT_HERE = {'ir_irmp': 'needs the IRMP C library', 'ieee488': 'needs 10 or more channels (the DS203 has 4)'}
MAX_LANES = 4
out = []
for pid in sorted(os.listdir(ddir)):
    if pid == 'common' or not os.path.isfile(os.path.join(ddir, pid, '__init__.py')):
        continue
    try:
        D = importlib.import_module(pid).Decoder
    except Exception as e:  # noqa
        out.append({'id': pid, 'name': pid, 'longname': pid, 'desc': '', 'unusable': 'import: %s' % e})
        continue

    def opt(o):
        r = {'id': o['id'], 'desc': o['desc'], 'default': o['default']}
        if 'values' in o:
            r['values'] = list(o['values'])
        return r
    d = {
        'id': D.id, 'name': D.name, 'longname': D.longname, 'desc': D.desc,
        'license': D.license, 'inputs': list(D.inputs), 'outputs': list(getattr(D, 'outputs', ())),
        'tags': list(getattr(D, 'tags', ())),
        'channels': [{'id': c['id'], 'name': c['name'], 'desc': c['desc']} for c in getattr(D, 'channels', ())],
        'optional': [{'id': c['id'], 'name': c['name'], 'desc': c['desc']} for c in getattr(D, 'optional_channels', ())],
        'options': [opt(o) for o in getattr(D, 'options', ())],
        'ann': [list(a) for a in getattr(D, 'annotations', ())],
        'rows': [[r[0], r[1], list(r[2])] for r in getattr(D, 'annotation_rows', ())],
        'binary': [list(b) for b in getattr(D, 'binary', ())],
    }
    if pid != D.id:
        d['pkg'] = pid
    why = NOT_HERE.get(pid)
    if not why and 'logic' in d['inputs'] and len(d['channels']) > MAX_LANES:
        why = 'needs %d channels (the DS203 has 4)' % len(d['channels'])
    if why:
        d['unusable'] = why
    out.append(d)
json.dump(out, sys.stdout, ensure_ascii=False, separators=(',', ':'))
sys.stdout.write('\n')
