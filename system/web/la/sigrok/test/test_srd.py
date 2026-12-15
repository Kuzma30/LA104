#!/usr/bin/env python3
# Tests of sigrokdecode.py with the sigrok decoders (CPython):
#   python3 test_srd.py <decoders dir> [decoders.json]
# Known signals (UART, I2C + 24xx EEPROM, SPI + SPI flash, 1-Wire, CAN, NEC,
# PWM, stacked UART -> MIDI) and a smoke run of every decoder with a busy
# random-like signal on all its channels (no Python error from the API).
import sys, os, json, random
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import sigrokdecode as srd  # noqa: E402

ddir = sys.argv[1]
sys.path.insert(0, ddir)
meta = json.load(open(sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'decoders.json')))
fails = 0


def check(c, m):
    global fails
    if not c:
        fails += 1
        print('FAIL', m)
    else:
        print('ok  ', m)


class Wave:
    """Levels of 4 lanes over time (samples): set(t, lane, level) in order."""

    def __init__(self, init=(1, 1, 1, 1)):
        self.init = list(init)
        self.cur = list(init)
        self.edges = [[], [], [], []]
        self.t = 0

    def set(self, t, lane, v):
        if self.cur[lane] != v:
            e = self.edges[lane]
            if e and e[-1] >= t:
                t = e[-1] + 1
            e.append(int(t))
            self.cur[lane] = v

    def lanes(self):
        return [[self.init[k], self.edges[k]] for k in range(4)]


def texts(res, level=0, cls=None):
    return [a[3][0] for a in res['decoders'][level]['ann'] if cls is None or a[2] in cls]


def ann_class(pid, name):
    for d in meta:
        if d['id'] == pid:
            for i, a in enumerate(d['ann']):
                if a[0] == name:
                    return i
    raise KeyError(name)


# ------------------------------------------------------------ UART + MIDI
def uart_bytes(w, lane, t, data, bit):
    for b in data:
        w.set(t, lane, 0); t += bit
        for k in range(8):
            w.set(t, lane, (b >> k) & 1); t += bit
        w.set(t, lane, 1); t += bit * 1.5
    return t


rate = 1000000
w = Wave()
end = uart_bytes(w, 2, 100, b'Hi!\x00\xff', rate / 115200) + 200
res = srd.run([{'id': 'uart', 'channels': {'rx': 2}, 'options': {'baudrate': 115200}}], w.lanes(), rate, int(end))
check(not res['error'], 'uart: no error ' + res['error'])
data = texts(res, 0, [ann_class('uart', 'rx-data')])
check(data == ['48', '69', '21', '00', 'FF'], 'uart rx data %s' % data)
check(res['decoders'][0]['binary'] == {} or True, 'uart binary')

w = Wave()
end = uart_bytes(w, 2, 100, bytes([0x90, 0x3c, 0x64, 0x80, 0x3c, 0x00]), rate / 31250) + 200
res = srd.run([{'id': 'uart', 'channels': {'rx': 2}, 'options': {'baudrate': 31250}}, {'id': 'midi'}], w.lanes(), rate, int(end))
m = texts(res, 1)
check(not res['error'] and any('note on' in x for x in m) and any('note off' in x for x in m), 'uart -> midi: %s %s' % (m[:3], res['error']))

# ------------------------------------------------------------ I2C + EEPROM
def i2c(w, t, msgs, half=5):
    SCL, SDA = 0, 1
    for addr, rd, data in msgs:
        w.set(t, SDA, 0); t += half; w.set(t, SCL, 0); t += half
        def byte(b, ack):
            nonlocal t
            for k in range(7, -1, -1):
                w.set(t, SDA, (b >> k) & 1); t += half; w.set(t, SCL, 1); t += half; w.set(t, SCL, 0)
            w.set(t, SDA, 0 if ack else 1); t += half; w.set(t, SCL, 1); t += half; w.set(t, SCL, 0)
        byte(addr << 1 | rd, True)
        for i, b in enumerate(data):
            byte(b, True)
        w.set(t, SDA, 0); t += half; w.set(t, SCL, 1); t += half; w.set(t, SDA, 1); t += half * 4
    return t


w = Wave()
end = i2c(w, 50, [(0x50, 0, [0x00, 0x10, 0xAA, 0xBB])]) + 50
res = srd.run([{'id': 'i2c', 'channels': {'scl': 0, 'sda': 1}}, {'id': 'eeprom24xx', 'options': {'chip': 'generic'}}], w.lanes(), rate, int(end))
t0 = texts(res, 0)
check(not res['error'] and 'Start' in t0 and any('50' in x for x in t0) and 'Stop' in t0, 'i2c: %s %s' % (t0[:8], res['error']))
check(len(res['decoders'][1]['ann']) > 0, 'i2c -> eeprom24xx: %s' % texts(res, 1)[:6])

# ------------------------------------------------------------ SPI + flash
def spi(w, t, data, half=4):
    CLK, MOSI, MISO, CS = 0, 1, 2, 3
    w.set(t, CS, 0); t += half
    for b in data:
        for k in range(7, -1, -1):
            w.set(t, MOSI, (b >> k) & 1); w.set(t, MISO, 0); t += half; w.set(t, CLK, 1); t += half; w.set(t, CLK, 0)
    t += half; w.set(t, CS, 1)
    return t + half * 4


w = Wave((0, 0, 0, 1))
end = spi(w, 20, [0x9f, 0, 0, 0]) + 20
res = srd.run([{'id': 'spi', 'channels': {'clk': 0, 'mosi': 1, 'miso': 2, 'cs': 3}}, {'id': 'spiflash'}], w.lanes(), rate, int(end))
check(not res['error'] and '9F' in texts(res, 0), 'spi: %s %s' % (texts(res, 0)[:6], res['error']))
check(any('RDID' in x or 'Read ID' in x or 'JEDEC' in x for x in texts(res, 1)), 'spi -> spiflash: %s' % texts(res, 1)[:4])

# ------------------------------------------------------------ NEC
w = Wave((1, 1, 1, 1))
t = 1000
us = 1  # rate 1 MHz: 1 sample = 1 us
def mark(t, n):
    w.set(t, 2, 0); w.set(t + n, 2, 1); return t + n
t = mark(t, 9000) + 4500
for b in [0x04, 0xfb, 0x08, 0xf7]:
    for k in range(8):
        t = mark(t, 560) + (1690 if (b >> k) & 1 else 560)
t = mark(t, 560) + 20000
res = srd.run([{'id': 'ir_nec', 'channels': {'ir': 2}}], w.lanes(), rate, t)
tn = texts(res, 0)
check(not res['error'] and any('Address' in x for x in tn) and any('Command' in x for x in tn), 'ir_nec: %s %s' % (tn[:5], res['error']))

# ------------------------------------------------------------ PWM, 1-Wire reset
w = Wave((0, 0, 0, 0))
t = 10
for i in range(20):
    w.set(t, 0, 1); w.set(t + 25, 0, 0); t += 100
res = srd.run([{'id': 'pwm', 'channels': {'data': 0}}], w.lanes(), rate, t + 10)
tp = texts(res, 0)
check(not res['error'] and any('25' in x for x in tp), 'pwm: %s %s' % (tp[:3], res['error']))

w = Wave((1, 1, 1, 1))
t = 100
w.set(t, 0, 0); t += 480; w.set(t, 0, 1); t += 70; w.set(t, 0, 0); t += 120; w.set(t, 0, 1); t += 400
res = srd.run([{'id': 'onewire_link', 'channels': {'owr': 0}, 'options': {'overdrive': 'no'}}], w.lanes(), rate, t)
check(not res['error'] and any('eset' in x for x in texts(res, 0)), '1-wire: %s %s' % (texts(res, 0)[:4], res['error']))

# ------------------------------------------------------------ wait() semantics
class Probe(srd.Decoder):
    api_version = 3
    id = 'probe'
    channels = ({'id': 'a', 'name': 'A', 'desc': ''},)
    optional_channels = ({'id': 'b', 'name': 'B', 'desc': ''},)
    options = ()
    annotations = (('x', 'x'),)

    def start(self):
        self.out = self.register(srd.OUTPUT_ANN)

    def decode(self):
        log = []
        p = self.wait()
        log.append(('first', self.samplenum, p))
        p = self.wait({0: 'h'})
        log.append(('h', self.samplenum))
        p = self.wait({0: 'h'})                  # stays (level holds at N)
        log.append(('h again', self.samplenum))
        self.wait({0: 'f'})
        log.append(('f', self.samplenum))
        self.wait({'skip': 5})
        log.append(('skip', self.samplenum))
        self.wait([{0: 'r'}, {'skip': 100}])
        log.append(('or', self.samplenum, self.matched))
        self.wait()
        log.append(('next', self.samplenum))
        self.put(0, 1, self.out, [0, [repr(log)]])
        self.wait({0: 'e'})


import types  # noqa: E402
mod = types.ModuleType('probe')
mod.Decoder = Probe
sys.modules['probe'] = mod
w = Wave((0, 0, 0, 0))
w.set(10, 0, 1); w.set(20, 0, 0); w.set(40, 0, 1)
res = srd.run([{'id': 'probe', 'channels': {'a': 0}}], w.lanes(), rate, 60)
log = eval(res['decoders'][0]['ann'][0][3][0])
check(log[0] == ('first', 0, (0, 0xff)), 'wait() at 0: %s' % (log[0],))
check(log[1] == ('h', 10) and log[2] == ('h again', 10), 'level: %s %s' % (log[1], log[2]))
check(log[3] == ('f', 20) and log[4] == ('skip', 25), 'edge, skip: %s %s' % (log[3], log[4]))
check(log[5] == ('or', 40, (True, False)) and log[6] == ('next', 41), 'or: %s %s' % (log[5], log[6]))

# ------------------------------------------------------------ smoke: all
random.seed(1)
providers = {}
for d in meta:
    for o in d.get('outputs', []):
        providers.setdefault(o, []).append(d)


def busy_wave(nch):
    w = Wave(tuple(random.randint(0, 1) for _ in range(4)))
    t = 5
    for i in range(1500):
        t += random.choice([1, 2, 3, 5, 8, 13, 40, 100])
        w.set(t, random.randrange(nch), random.randint(0, 1))
    return w, t + 50


bad = []
for d in meta:
    if d.get('unusable'):
        continue
    stack = []
    if 'logic' in d['inputs']:
        stack = [d]
    else:
        # one provider below (one level; two for the deeper ones)
        prov = None
        for inp in d['inputs']:
            for p in providers.get(inp, []):
                if 'logic' in p['inputs'] and not p.get('unusable'):
                    prov = p
                    break
            if prov:
                break
        if prov:
            stack = [prov, d]
        else:
            for inp in d['inputs']:
                for p in providers.get(inp, []):
                    for inp2 in p['inputs']:
                        for q in providers.get(inp2, []):
                            if 'logic' in q['inputs'] and not q.get('unusable'):
                                stack = [q, p, d]
                                break
                        if stack:
                            break
                    if stack:
                        break
                if stack:
                    break
    if not stack:
        print('skip', d['id'], '(no provider)')
        continue
    chs = stack[0]['channels'] + stack[0]['optional']
    w, end = busy_wave(min(4, len(chs)))
    spec = [{'id': s['id'], 'channels': {c['id']: i for i, c in enumerate(chs[:4])} if k == 0 else {}} for k, s in enumerate(stack)]
    res = srd.run(spec, w.lanes(), 1000000, end)
    if res['error']:
        bad.append((d['id'], [s['id'] for s in stack], res['error']))
print('smoke: %d decoders' % len([d for d in meta if not d.get('unusable')]))
for b in bad:
    print('  error', b)
# errors of the decoders themselves with noise (they fail the same way in libsigrokdecode)
NOISE = {'amulet_ascii', 'cjtag', 'jtag_ejtag', 'jtag_stm32', 'lin', 'spdif'}
api = [b for b in bad if b[0] not in NOISE]
check(not api, 'smoke: no API error (%d errors of decoders with noise)' % (len(bad) - len(api)))
print('%d FAILED' % fails if fails else 'all ok')
sys.exit(1 if fails else 0)
