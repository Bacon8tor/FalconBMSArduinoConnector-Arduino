// Runs the I2C examples on three simulated Unos wired together, with a pretend
// PC app on the master's USB port. Also covers FBAC_VJoy.h, with and without I2C.
//   pio run -d test/i2c -e uno_master -e uno_panel -e uno_monitor -e uno_switches -e uno_vjoy -e uno_full
//   node test/i2c/check.mjs [name of one test]
// Needs avr8js: npm i --prefix test/i2c avr8js  (or AVR8JS=<folder with node_modules>)
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
process.env.AVR8JS ??= fileURLToPath(new URL('.', import.meta.url)).replace(/[\\/]$/, '');
const {Bus} = await import('./bus.mjs');
const {AVRADC, adcConfig} = createRequire(process.env.AVR8JS + '/')('avr8js');

const hex = n => fileURLToPath(new URL(`.pio/build/uno_${n}/firmware.hex`, import.meta.url));
const bytes = (T, v) => [...new Uint8Array(new T(v).buffer)];
const CAUTION = 1, FIRE = 0x20, FUEL_LOW = 0x400000, NOSE = 0x10000; // FIRE etc. in lightBits, NOSE in lightBits3
const DED = ['UHF  292.30  STPT  12', 'LINE TWO \xaa\xa5\xf8\xff', '', '  VHF  1   10:25:33', 'M1 3 C  6400  MAN  T75X'].map(s => s.padEnd(24));

class Pc {
  constructor(bus, master, version = 2, inputs = true) {
    this.frame = null; this.got = []; this.damaged = 0; this.garble = b => b;
    Object.assign(this, {bus, master, version, inputs, on: false, lights: [0, 0, 0, 0], fuel: 0, asked: {}, ack: false});
    master.onByte = c => {
      if (!this.on) return;
      if (this.frame || (inputs && c === 0x45)) return this.input(this.garble(c));
      if (c === 0x5a) { this.ack = true; return; }
      this.asked[c] = (this.asked[c] || 0) + 1;
      let type = c, d = c === 0x0f ? [0xab] : c >= 1 && c <= 4 ? bytes(Uint32Array, [this.lights[c - 1]])
        : c === 0x13 ? bytes(Uint32Array, [0, 0, 0, 0, 0]) : c === 5 ? [...DED.join('')].map(x => x.charCodeAt(0)) : c === 6 ? bytes(Float32Array, [this.fuel]) : null;
      if (version >= 2) d = c === 0x43 ? [2, inputs ? 1 : 0] : c === 0x44 ? bytes(Uint32Array, [...this.lights, 0, 0, 0, 0, 0]) : d;
      if (!d) { type = 0; d = []; }
      this.reply(type, d);
    };
  }
  reply(type, d) {
    const {sim} = this.master; // the request has to cross the wire before an answer can start
    sim.nextByte = Math.max(sim.nextByte, sim.cpu.cycles + 2 * 160e6 / sim.baud);
    sim.rx.push(0xaa, type, d.length, ...d, (type + d.length + d.reduce((a, x) => a + x, 0)) & 255);
  }
  // Buttons and axes: [0x45][len][source][buttonBytes][axisMask][buttons][axes][sum]
  input(c) {
    const f = this.frame ??= [];
    f.push(f.length ? c : 0x45);
    if (f.length < 2 || f.length < Math.min(f[1], 35) + 3) return;
    this.frame = null;
    const ok = f[1] <= 35 && (f.slice(0, -1).reduce((a, x) => a + x, 0) & 255) === f.at(-1);
    if (!ok) { this.damaged++; return this.reply(0x45, [0xff]); }
    const [source, n, mask] = f.slice(2), buttons = [], axes = {};
    for (let i = 0; i < n * 8; i++) if (f[5 + (i >> 3)] >> (i & 7) & 1) buttons.push(i + 1);
    let at = 5 + n;
    for (let i = 0; i < 8; i++) if (mask >> i & 1) { axes[i] = f[at] | f[at + 1] << 8; at += 2; }
    assert.equal(at, f.length - 1, 'frame length');
    this.got.push({at: this.bus.now / 16000, source, buttons: buttons.join(), axes});
    this.reply(0x45, [1]);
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
// Inputs: one board on USB, or the master with two slaves
const press = (b, n, down) => b.sim.ports[n < 8 ? 'D' : 'B'].setPin(n % 8, !down); // pulled up, pressed is low
function inputBoard({inputs = true} = {}) {
  const bus = new Bus(), board = bus.add(hex('vjoy')), pc = new Pc(bus, board, 2, inputs);
  const adc = new AVRADC(board.sim.cpu, adcConfig); adc.channelValues[0] = 2.5;
  for (const n of [2, 3, 5, 6]) press(board, n, false);
  bus.run(70); pc.connect();
  const last = () => pc.got.at(-1)?.buttons;
  const gives = (want, ms = 200) => { if (!bus.run(ms, () => last() === want)) assert.fail(`buttons ${last()}, expected ${want}`); };
  return {bus, board, pc, adc, last, gives};
}
function inputSlaves(names = ['full', 'switches']) {
  const bus = new Bus(), master = bus.add(hex('master')), slaves = names.map(n => bus.add(hex(n))), pc = new Pc(bus, master);
  const sw = slaves[names.indexOf('switches')];
  for (const n of [2, 3, 4, 5]) press(sw, n, false);
  bus.run(70); pc.connect();
  const last = s => pc.got.findLast(g => g.source === s);
  const gives = (s, want, ms = 1500) => { if (!bus.run(ms, () => last(s)?.buttons === want)) assert.fail(`board ${s}: ${last(s)?.buttons}, expected ${want}`); };
  return {bus, master, pc, sw, last, gives};
}
const ALL = Array.from({length: 128}, (_, i) => i + 1).filter(i => i % 3 === 0).join();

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
  vjoyInputs() {
    const {bus, board, pc, adc, gives} = inputBoard();
    gives('3'); // the switch is off
    const t = bus.now; press(board, 5, true); gives('1,3'); const delay = (bus.now - t) / 16000;
    press(board, 5, false); gives('3');
    press(board, 6, true); gives('2'); press(board, 6, false); gives('3');
    // Six quick clicks one way, then two back. Every click must arrive as its own press.
    for (const [n, a, b, button] of [[6, 2, 3, '3,4'], [2, 3, 2, '3,5']]) {
      pc.got = [];
      for (let i = 0; i < n; i++) for (const [pin, down] of [[a, true], [b, true], [a, false], [b, false]]) { press(board, pin, down); bus.run(2); }
      bus.run(n * 120 + 100);
      const seen = pc.got.map(g => g.buttons).filter((x, i, l) => x !== l[i - 1] && x !== '3');
      assert.deepEqual(seen, Array(n).fill(button));
    }
    for (const [volts, want] of [[5, 32767], [0, 0], [2.5, 16383]]) {
      adc.channelValues[0] = volts; bus.run(200);
      assert(Math.abs(pc.got.at(-1).axes[0] - want) < 120, `${volts} V gives ${pc.got.at(-1).axes[0]}`);
    }
    pc.got = []; bus.run(2000); assert(pc.got.length >= 3 && pc.got.length <= 5, `${pc.got.length} messages in 2 s at rest`);
    return `a button takes ${delay.toFixed(1)} ms`;
  },
  vjoyOldPcApp() { // it would take the payload for commands
    const {bus, board, pc} = inputBoard({inputs: false});
    for (let i = 0; i < 10; i++) { press(board, 5, i % 2); bus.run(150); }
    assert.equal(pc.asked[0x45], undefined); assert(pc.asked[0x43] >= 1);
    assert.deepEqual(Object.keys(pc.asked).filter(c => ![0x0f, 0x43].includes(+c)), []);
  },
  vjoyDamaged() { // one byte in 40 damaged on the way to the PC
    const {bus, board, pc, gives} = inputBoard();
    gives('3');
    let seed = 3; pc.garble = b => { seed = Math.imul(seed, 1103515245) + 12345 >>> 0; return (seed >>> 16) % 40 ? b : b ^ 1 << (seed >>> 8) % 8; };
    for (let i = 0; i < 20; i++) { press(board, 5, true); gives('1,3', 1500); press(board, 5, false); gives('3', 1500); }
    assert(pc.got.every(g => ['3', '1,3'].includes(g.buttons) && g.source === 0), 'a wrong button'); assert(pc.damaged > 3);
    return `${pc.damaged} damaged messages sent again`;
  },
  vjoyPcGone() {
    const {bus, board, pc, gives} = inputBoard();
    press(board, 5, true); gives('1,3'); bus.run(5); assert.equal(board.sim.pin(13), 'HIGH');
    pc.on = false; bus.run(3500); assert.equal(board.sim.pin(13), 'LOW');
    press(board, 5, false); press(board, 6, true); pc.got = []; pc.connect(); gives('2', 1000);
    assert(pc.got.every(g => g.buttons === '2'), 'old state sent');
  },
  vjoySlaves() {
    const {bus, pc, sw, last, gives} = inputSlaves();
    gives(0x10, ALL, 4000); assert.deepEqual(Object.values(last(0x10).axes), [1, 2, 3, 4, 5, 6, 7, 8].map(i => Math.floor(i * 32767 / 8)));
    gives(0x11, '', 4000);
    const t = bus.now; press(sw, 2, true); gives(0x11, '33'); const delay = (bus.now - t) / 16000;
    press(sw, 5, true); gives(0x11, '33,36'); press(sw, 2, false); gives(0x11, '36');
    pc.lights = [CAUTION, 0, 0, 0]; assert(bus.run(500, () => sw.sim.pin(7) === 'HIGH'), 'light on the same board');
    assert.equal(pc.damaged, 0);
    return `a slave's switch takes ${delay.toFixed(1)} ms`;
  },
  vjoyNoise() { // one byte in 300 damaged on the I2C wires
    const {bus, pc, sw, gives} = inputSlaves();
    gives(0x10, ALL, 4000); gives(0x11, '', 4000);
    let seed = 7, hits = 0;
    bus.corrupt = b => { seed = Math.imul(seed, 1103515245) + 12345 >>> 0; if ((seed >>> 16) % 300) return b; hits++; return b ^ 1 << (seed >>> 8) % 8; };
    for (let i = 0; i < 8; i++) { press(sw, 2, true); gives(0x11, '33'); press(sw, 2, false); gives(0x11, ''); }
    for (const g of pc.got) assert(g.source === 0x10 ? g.buttons === ALL : g.source === 0x11 && ['', '33'].includes(g.buttons), 'wrong: ' + JSON.stringify(g));
    assert(hits > 10, `${hits} hits`);
    return `${hits} damaged bytes, no wrong button`;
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
