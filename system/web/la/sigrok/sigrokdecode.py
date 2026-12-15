##
## sigrokdecode for the web page of the DS203 logic analyzer (la/)
##
## A small Python implementation of the decoder API of libsigrokdecode
## (API version 3) for the protocol decoders of sigrok, run by Pyodide in the
## browser (or by CPython for the tests). The capture is a list of edges per
## lane (not one byte per sample), so wait() jumps from edge to edge; the
## semantics follow libsigrokdecode (instance.c, type_decoder.c): a match at
## sample N keeps N as the current sample, the next wait() starts there with
## the pins of N as the old pins (an edge needs a change after N), 'skip': n
## matches at N + n, wait() / wait({}) advance one sample (none at sample 0),
## the value of an unused channel is 0xff.
##
## Copyright (C) 2026 the LA104 / DS203 authors
##
## This program is free software; you can redistribute it and/or modify
## it under the terms of the GNU General Public License as published by
## the Free Software Foundation; either version 3 of the License, or
## (at your option) any later version.
##

from bisect import bisect_left, bisect_right
import importlib
import sys

OUTPUT_ANN = 0
OUTPUT_PYTHON = 1
OUTPUT_BINARY = 2
OUTPUT_LOGIC = 3
OUTPUT_META = 4

SRD_CONF_SAMPLERATE = 10000

# the decoders stop after this many wait() calls (decoders that look at every
# sample of a long capture)
MAX_WAITS = 3000000


class _Stop(BaseException):
    """The end of the samples (after the EOFError), or the step limit."""


class Lane:
    """One input: its level at sample 0 and the samples where it changes."""

    def __init__(self, level0, edges):
        self.v0 = 1 if level0 else 0
        self.t = list(edges)

    def value(self, s):
        return self.v0 ^ (bisect_right(self.t, s) & 1)

    def is_edge(self, s):
        i = bisect_left(self.t, s)
        return i < len(self.t) and self.t[i] == s

    def next_edge(self, s):
        """The first change at a sample > s (None: none)."""
        i = bisect_right(self.t, s)
        return self.t[i] if i < len(self.t) else None


class Decoder(object):
    """The base class of every decoder (the decoders do not call its __init__)."""

    def register(self, output_type, meta=None, proto_id=None):
        ctx = self._srd
        oid = len(ctx.outputs)
        ctx.outputs.append(output_type)
        return oid

    def put(self, ss, es, oid, data):
        self._srd.put(int(ss), int(es), oid, data)

    def wait(self, conds=None):
        return self._srd.wait(conds)

    def has_channel(self, index):
        lanes = self._srd.lanes
        return 0 <= index < len(lanes) and lanes[index] is not None


class Context(object):
    """The state of one decoder instance of a stack."""

    def __init__(self, inst, session, level):
        self.inst = inst
        self.session = session
        self.level = level
        self.outputs = []
        self.lanes = []
        self.cur = 0
        self.first = True
        self.eof = False
        self.waits = 0
        self.ann = []              # [ss, es, class, texts]
        self.binary = {}           # class -> bytearray
        self.above = []            # contexts stacked on this one

    # -------------------------------------------------------------- output
    def put(self, ss, es, oid, data):
        kind = self.outputs[oid] if 0 <= oid < len(self.outputs) else None
        if kind == OUTPUT_ANN:
            cls, texts = data[0], data[1]
            self.ann.append([ss, es, int(cls), [str(x) for x in texts]])
            if len(self.ann) > self.session.max_ann:
                self.session.note = 'too many annotations, stopped'
                raise _Stop()
        elif kind == OUTPUT_PYTHON:
            for c in self.above:
                c.inst.decode(ss, es, data)
        elif kind == OUTPUT_BINARY:
            cls, b = data[0], data[1]
            self.binary.setdefault(int(cls), bytearray()).extend(bytes(b))

    # -------------------------------------------------------------- wait
    def wait(self, conds):
        if self.eof:
            raise _Stop()
        self.waits += 1
        if self.waits > MAX_WAITS:
            self.session.note = 'too many steps (a decoder that looks at every sample), stopped'
            raise _Stop()
        end = self.session.end
        N = self.cur
        if conds is None:
            conds = []
        if isinstance(conds, dict):
            conds = [conds]
        conds = list(conds)
        if not conds or not any(conds):
            skip = 0 if (N == 0 and self.first) else 1
            conds = [{'skip': skip}]
        self.first = False
        best = None
        for c in conds:
            if not c:
                continue
            s = self.earliest(c, N, end)
            if s is not None and (best is None or s < best):
                best = s
        if best is None or best >= end:
            self.cur = end
            self.inst.samplenum = end
            self.eof = True
            raise EOFError()
        self.cur = best
        self.inst.samplenum = best
        self.inst.matched = tuple(bool(c) and self.matches(c, best, N) for c in conds)
        return self.pins(best)

    def pins(self, s):
        return tuple(0xff if ln is None else ln.value(s) for ln in self.lanes)

    def terms(self, c):
        edges, levels, stable, skip = [], [], [], 0
        for k, v in c.items():
            if k == 'skip':
                skip = int(v)
                continue
            if not isinstance(k, int):
                skip = int(v)                    # libsigrokdecode: any string key
                continue
            ln = self.lanes[k] if 0 <= k < len(self.lanes) else None
            if ln is None:
                return None
            v = str(v)[:1]                       # the first letter counts ('falling')
            if v in ('r', 'f', 'e'):
                edges.append((ln, v))
            elif v in ('h', 'l'):
                levels.append((ln, 1 if v == 'h' else 0))
            elif v == 'n':
                stable.append(ln)
            else:
                raise ValueError('wait(): unknown condition %r' % (v,))
        if skip < 0:
            return None
        return edges, levels, stable, skip

    def matches(self, c, s, N):
        t = self.terms(c)
        if t is None:
            return False
        edges, levels, stable, skip = t
        if s < N + skip:
            return False
        for ln, k in edges:
            if s <= N or not ln.is_edge(s):
                return False
            v = ln.value(s)
            if (k == 'r' and v != 1) or (k == 'f' and v != 0):
                return False
        for ln, want in levels:
            if ln.value(s) != want:
                return False
        for ln in stable:
            if s > N and ln.is_edge(s):
                return False
        return True

    def earliest(self, c, N, end):
        t = self.terms(c)
        if t is None:
            return None
        edges, levels, stable, skip = t
        lo = N + skip
        if edges:
            ln0 = edges[0][0]
            s = max(lo, N + 1) - 1
            while True:
                s = ln0.next_edge(s)
                if s is None or s >= end:
                    return None
                if self.matches(c, s, N):
                    return s
        s = lo
        while s < end:
            moved = False
            for ln, want in levels:
                if ln.value(s) != want:
                    nx = ln.next_edge(s)
                    if nx is None:
                        return None
                    s = nx
                    moved = True
                    break
            if moved:
                continue
            for ln in stable:
                if s > N and ln.is_edge(s):
                    s += 1
                    moved = True
                    break
            if not moved:
                return s
        return None


class Session(object):
    def __init__(self, samplerate, end, max_ann=200000):
        self.samplerate = samplerate
        self.end = end
        self.max_ann = max_ann
        self.note = ''


def load(pd_id):
    """The decoder class of the package pd_id (decoders/<pd_id>)."""
    mod = importlib.import_module(pd_id)
    return mod.Decoder


def _opt_value(default, v):
    if v is None:
        return default
    if isinstance(default, bool):
        return bool(v)
    if isinstance(default, int):
        try:
            return int(v)
        except (TypeError, ValueError):
            return int(float(v))
    if isinstance(default, float):
        return float(v)
    return str(v)


def run(stack, lanes, samplerate, end, max_ann=200000):
    """Decodes the capture with a stack of decoders.

    stack: [{'id': 'uart', 'channels': {'rx': 2, ...}, 'options': {...}}, ...]
    (the first gets the logic samples, each next one the Python output of the
    one below); lanes: [[level0, [edges...]], ...] per input lane.
    Returns {'decoders': [{'id', 'ann': [[ss, es, cls, [texts]]...],
    'binary': {cls: bytes}}...], 'note', 'error'}.
    """
    session = Session(samplerate, end, max_ann)
    ctxs = []
    error = ''
    lane_objs = [Lane(l[0], l[1]) for l in lanes]
    for level, spec in enumerate(stack):
        cls = load(spec['id'])
        inst = cls()
        ctx = Context(inst, session, level)
        inst._srd = ctx
        opts = {}
        given = spec.get('options') or {}
        for o in getattr(cls, 'options', ()):
            opts[o['id']] = _opt_value(o['default'], given.get(o['id']))
        inst.options = opts
        inst.samplenum = 0
        inst.matched = None
        chs = list(getattr(cls, 'channels', ())) + list(getattr(cls, 'optional_channels', ()))
        want = spec.get('channels') or {}
        ctx.lanes = []
        for ch in chs:
            k = want.get(ch['id'])
            ctx.lanes.append(lane_objs[k] if k is not None and 0 <= k < len(lane_objs) else None)
        if ctxs:
            ctxs[-1].above.append(ctx)
        ctxs.append(ctx)
    try:
        for ctx in ctxs:
            if hasattr(ctx.inst, 'reset'):
                pass                 # the decoders call reset() in __init__
            if hasattr(ctx.inst, 'metadata'):
                ctx.inst.metadata(SRD_CONF_SAMPLERATE, int(samplerate))
            if hasattr(ctx.inst, 'start'):
                ctx.inst.start()
        bottom = ctxs[0]
        try:
            bottom.inst.decode()
        except (EOFError, _Stop):
            pass
    except Exception as e:           # a decoder failed: keep what it gave
        import traceback
        tb = traceback.extract_tb(sys.exc_info()[2])
        where = ''
        for fr in reversed(tb):
            if '/decoders/' in fr.filename or fr.filename.startswith('decoders'):
                where = ' (%s:%d)' % (fr.filename.split('decoders/')[-1], fr.lineno)
                break
        error = '%s: %s%s' % (type(e).__name__, e, where)
    except _Stop:
        pass
    out = []
    for ctx in ctxs:
        out.append({'id': stack[ctx.level]['id'], 'ann': ctx.ann,
                    'binary': {k: bytes(v) for k, v in ctx.binary.items()}})
    return {'decoders': out, 'note': session.note, 'error': error}
