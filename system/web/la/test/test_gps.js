// node test/test_gps.js: the GPS NMEA decoder of la_decoder.wasm in the page
// (LaDec): RMC, GGA, a sentence with a bad checksum and PPS, the frames,
// their texts, the statistics and the trigger on a sentence.
'use strict';
const fs = require('fs');
global.LaDec = require('../js/dec.js');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };

const nmea = (body, bad) => {
  let x = 0;
  for (const ch of body) x ^= ch.charCodeAt(0);
  if (bad) x ^= 1;
  return '$' + body + '*' + x.toString(16).toUpperCase().padStart(2, '0') + '\r\n';
};

(async () => {
  await LaDec.load(fs.readFileSync(__dirname + '/../la_decoder.wasm'));
  const P = LaDec.P, K = LaDec.K;
  ok(LaDec.name(P.Gps) === 'GPS NMEA', 'protocol name');
  ok(LaDec.roles(P.Gps).map(r => r.name).join() === 'RX,TX,PPS', 'roles RX, TX, PPS');
  const c = LaDec.defaults(P.Gps);
  ok(c.lane[P.Gps].join() === '2,-1,-1,-1', 'defaults: RX on C');
  c.lane[P.Gps][2] = 0;                       // PPS on A
  // events: state bit 0 C, 1 D, 2 A, 3 B; 9600 Bd 8N1 at 1 MHz
  const rate = 1e6, bit = rate / 9600, ch = [[2000, 4, 1], [3000, 4, 0]];
  const text = nmea('GPRMC,092751.000,A,5027.0150,N,03031.4520,E,0.15,84.4,151226,,,A') +
    nmea('GNGGA,092752.000,5027.0150,N,03031.4520,E,1,09,0.95,180.2,M,26.3,M,,') +
    nmea('GPVTG,84.4,T,,M,0.15,N,0.28,K,A', true);
  let t = 7000;
  for (const b of Buffer.from(text, 'latin1')) {
    ch.push([t, 1, 0]); t += bit;
    for (let k = 0; k < 8; k++) { ch.push([t, 1, (b >> k) & 1]); t += bit; }
    ch.push([t, 1, 1]); t += bit;
  }
  let state = 1;
  const ev = [state << 28];
  for (const [tt, m, l] of ch) {
    const s2 = l ? state | m : state & ~m;
    if (s2 === state) continue;
    state = s2;
    ev.push(((state << 28) | Math.round(tt)) >>> 0);
  }
  const cap = { ev: Uint32Array.from(ev), end: Math.round(t + 2000), rate };
  const r = LaDec.run(c, cap);
  const st = r.stats;
  ok(st.baud === 9600, 'baud ' + st.baud);
  ok(st.gpsSent === 3 && st.gpsBad === 1, 'sentences 3, bad 1: ' + st.gpsSent + ' ' + st.gpsBad);
  ok(st.gpsTime === (9 * 3600 + 27 * 60 + 52) * 1000, 'time of GGA: ' + st.gpsTime);
  ok(st.gpsQual === 1 && st.gpsSats === 9 && st.gpsFix === 65, 'fix A, quality 1, 9 satellites');
  ok(st.gpsPps === 1 && st.gpsPpsDelay === 5000, 'PPS: 5 ms to the sentence ' + st.gpsPpsDelay);
  const heads = r.frames.filter(f => f.kind === K.GpsHead);
  ok(heads.map(f => f.long).join() === '$GPRMC,$GNGGA,$GPVTG broken', 'heads: ' + heads.map(f => f.long).join());
  ok(heads.map(f => f.text).join() === 'RMC,GGA,VTG!', 'short heads');
  const lat = r.frames.find(f => f.kind === K.GpsField && f.aux === 89);
  ok(lat && lat.long === '50.4502500N' && lat.text === '50.45025N', 'latitude: ' + (lat && lat.long));
  const lon = r.frames.find(f => f.kind === K.GpsField && f.aux === 88);
  ok(lon && lon.long === '30.5242000E', 'longitude: ' + (lon && lon.long));
  const alt = r.frames.find(f => f.kind === K.GpsField && f.aux === 65);
  ok(alt && alt.long === 'alt 180.2 m', 'altitude: ' + (alt && alt.long));
  const kmh = r.frames.find(f => f.kind === K.GpsField && f.aux === 77);
  ok(kmh && kmh.long === '0.28 km/h', 'VTG km/h: ' + (kmh && kmh.long));
  const ck = r.frames.filter(f => f.kind === K.GpsCk);
  ok(ck.length === 3 && (ck[2].flags & 1) && / bad, computed /.test(ck[2].long), 'checksums: ' + ck.map(f => f.long).join(' | '));
  const pps = r.frames.find(f => f.kind === K.GpsPps);
  ok(pps && pps.long === 'PPS, sentence after 5.00ms', 'PPS: ' + (pps && pps.long));
  // trigger: the sentence GGA (its letters as the value)
  c.tCond[P.Gps] = LaDec.conds(P.Gps).findIndex(x => x.name === 'sentence');
  c.tValue = 0x474741; c.tMask = 0xffffff;
  const r2 = LaDec.run(c, cap, false);
  ok(r2.trigger >= 0 && r2.frames[r2.trigger].kind === K.GpsHead && r2.frames[r2.trigger].v === 0x474741, 'trigger on GGA');
  c.tCond[P.Gps] = LaDec.conds(P.Gps).findIndex(x => x.name === 'error');
  const r3 = LaDec.run(c, cap, false);
  ok(r3.trigger >= 0 && r3.frames[r3.trigger].kind === K.GpsHead && (r3.frames[r3.trigger].flags & 1), 'trigger on the broken sentence');
  console.log(fails ? fails + ' FAILED' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
