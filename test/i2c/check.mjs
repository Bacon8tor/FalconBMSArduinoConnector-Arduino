// Runs the I2C examples on three simulated Unos wired together, with a pretend
// PC app on the master's USB port.
//   pio run -d test/i2c -e uno_master -e uno_panel -e uno_monitor
//   node test/i2c/check.mjs [name of one test]
// Needs avr8js: npm i --prefix test/i2c avr8js  (or AVR8JS=<folder with node_modules>)
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
process.env.AVR8JS ??= fileURLToPath(new URL('.', import.meta.url)).replace(/[\\/]$/, '');
const {Bus} = await import('./bus.mjs');

const hex = n => fileURLToPath(new URL(`.pio/build/uno_${n}/firmware.hex`, import.meta.url));
const bytes = (T, v) => [...new Uint8Array(new T(v).buffer)];
const CAUTION = 1, FIRE = 0x20, FUEL_LOW = 0x400000, NOSE = 0x10000; // FIRE etc. in lightBits, NOSE in lightBits3
const DED = ['UHF  292.30  STPT  12', 'LINE TWO \xaa\xa5\xf8\xff', '', '  VHF  1   10:25:33', 'M1 3 C  6400  MAN  T75X'].map(s => s.padEnd(24));

class Pc {
  constructor(bus, master, version = 2) {
    Object.assign(this, {bus, master, version, on: false, lights: [0, 0, 0, 0], fuel: 0, asked: {}, ack: false});
    master.onByte = c => {
      if (!this.on) return;
      if (c === 0x5a) { this.ack = true; return; }
      this.asked[c] = (this.asked[c] || 0) + 1;
      let type = c, d = c === 0x0f ? [0xab] : c >= 1 && c <= 4 ? bytes(Uint32Array, [this.lights[c - 1]])
        : c === 0x13 ? bytes(Uint32Array, [0, 0, 0, 0, 0]) : c === 5 ? [...DED.join('')].map(x => x.charCodeAt(0)) : c === 6 ? bytes(Float32Array, [this.fuel]) : null;
      if (version >= 2) d = c === 0x43 ? [2, 0] : c === 0x44 ? bytes(Uint32Array, [...this.lights, 0, 0, 0, 0, 0]) : d;
      if (!d) { type = 0; d = []; }
      master.sim.rx.push(0xaa, type, d.length, ...d, (type + d.length + d.reduce((a, x) => a + x, 0)) & 255);
    };
  }
  connect() { this.on = true; this.ack = false; for (let i = 0; i < 10 && !this.ack; i++) { this.master.sim.rx.push(0xa5); this.bus.run(200, () => this.ack); } assert(this.ack, 'master did not answer the handshake'); }
}
function setup({version, connect = true} = {}) {
  const bus = new Bus(), master = bus.add(hex('master')), panel = bus.add(hex('panel')), monitor = bus.add(hex('monitor'));
  const pc = new Pc(bus, master, version);
  const lamps = () => [4, 5, 6, 7].map(n => panel.sim.pin(n) === 'HIGH' ? 1 : 0).join('');
  const shows = (want, ms = 400) => { if (!bus.run(ms, () => lamps() === want)) assert.fail(`panel shows ${lamps()}, expected ${want}`); };
  const says = (want, ms = 2500) => { monitor.text = ''; if (!bus.run(ms, () => monitor.text.includes(want))) assert.fail(`monitor: ${JSON.stringify(monitor.text)}, expected ${JSON.stringify(want)}`); };
  if (connect) { bus.run(50); pc.connect(); pc.lights = [CAUTION | FUEL_LOW, 0, NOSE, 0]; shows('1011', 3000); }
  return {bus, master, panel, monitor, pc, lamps, shows, says};
}
const report = fuel => `Master Caution: ON\r\nFuel flow: ${fuel}\r\n${DED.join('\r\n')}\r\n`;

const tests = {
  data() {
    const {bus, master, pc, shows, says} = setup();
    for (const [l, want] of [[[FIRE, 0, 0, 0], '0100'], [[0, 0, 0, 0], '0000'], [[CAUTION | FIRE | FUEL_LOW, 0, NOSE, 0], '1111']]) { pc.lights = l; shows(want); }
    assert.equal(master.sim.pin(13), 'HIGH', "the master's own light");
    pc.fuel = 12345.5; bus.run(1100);
    says(report('12345.50'));
    pc.asked = {}; bus.run(1000);
    return `${pc.asked[0x44]} light updates per second over the one cable`;
  },
  oldPcApp() { // FBAC <= 0.5 has no combined lights request
    const {pc, shows, says} = setup({version: 1});
    pc.fuel = 500; pc.lights = [FIRE | CAUTION, 0, 0, 0]; shows('1100', 1500);
    says(report('500.00'));
    assert(pc.asked[1] > 0);
  },
  pcGone() {
    const {bus, pc, master, lamps, shows, says} = setup();
    pc.on = false; shows('0000', 4000); bus.run(1500); says('waiting for the PC app');
    assert.equal(master.sim.pin(13), 'LOW');
    bus.run(500); assert.equal(lamps(), '0000');
    pc.connect(); shows('1011', 3000); says(report('0.00'), 5000);
  },
  slaveUnplugged() {
    const {bus, pc, monitor, shows, says} = setup();
    for (let i = 0; i < 3; i++) { // in the middle of a transfer
      assert(bus.run(3000, () => bus.slave === monitor.twi && bus.phase === (i ? 'write' : 'read')), 'no transfer seen');
      bus.run(0.2); bus.power(monitor, false);
      for (const want of ['0100', '1011']) { pc.lights = want === '0100' ? [FIRE, 0, 0, 0] : [CAUTION | FUEL_LOW, 0, NOSE, 0]; shows(want, 800); }
      bus.power(monitor, true); says(report('0.00'), 6000);
    }
  },
  masterRestarts() {
    const {bus, master, pc, shows, says} = setup({connect: false});
    bus.power(master, false); says('No master', 4000);
    bus.power(master, true); says('waiting for the PC app', 3500);
    pc.connect(); pc.lights = [CAUTION, 0, 0, 0]; shows('1000', 3000);
    bus.power(master, false); pc.on = false; shows('0000', 4000);
    bus.power(master, true); bus.run(50); pc.connect(); shows('1000', 4000);
  },
  busyMaster() { // its loop stalls for 300 ms, so replies come after the slave gave up
    const {bus, pc, master, shows, says} = setup();
    for (let i = 0; i < 8; i++) {
      pc.asked = {};
      bus.run(500, () => pc.asked[0x44] > i % 3);
      master.start += 300 * 16000;
      bus.run(330);
    }
    for (const [l, want] of [[FIRE, '0100'], [CAUTION, '1000']]) { pc.lights = [l, 0, 0, 0]; shows(want); }
    says(report('0.00'), 4000);
  },
  noise() { // one byte in 300 damaged
    const {bus, monitor, lamps, says} = setup();
    says(report('0.00'), 4000);
    let seed = 7, hits = 0;
    bus.corrupt = b => { seed = Math.imul(seed, 1103515245) + 12345 >>> 0; if ((seed >>> 16) % 300) return b; hits++; return b ^ 1 << (seed >>> 8) % 8; };
    let wrong = 0, good = 0; monitor.text = '';
    bus.run(8000, () => { if (lamps() !== '1011') wrong++; });
    for (const line of monitor.text.split('\r\n').slice(1, -1))
      if (DED.includes(line) || ['Master Caution: ON', 'Fuel flow: 0.00'].includes(line)) good++; else assert.fail('wrong text: ' + JSON.stringify(line));
    assert.equal(wrong, 0, 'a light flickered'); assert(good > 20 && hits > 20, `${good} lines, ${hits} hits`);
    return `${hits} damaged bytes, nothing wrong on display`;
  },
  stuckBus() { // a shorted wire must not freeze the master
    const {bus, pc, master, shows} = setup();
    bus.stuck = true; bus.run(500);
    for (const on of [0, 1, 0, 1]) { pc.lights = [on, 0, 0, 0]; assert(bus.run(500, () => master.sim.pin(13) === (on ? 'HIGH' : 'LOW')), 'master froze'); }
    bus.stuck = false; shows('1000', 4000);
  },
};

const one = process.argv[2];
if (one) { const note = tests[one](); console.log(`ok   ${one}${note ? ': ' + note : ''}`); }
else {
  const codes = await Promise.all(Object.keys(tests).map(n => new Promise(r => spawn(process.execPath, [process.argv[1], n], {stdio: 'inherit'}).on('exit', r))));
  process.exitCode = codes.some(c => c) ? 1 : 0;
}
