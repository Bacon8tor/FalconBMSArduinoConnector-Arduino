// Tests the flasher without a board:  node test/check.mjs [names|uno|nano|mega|start|deduino|full]
// Needs avr8js (npm i avr8js, or AVR8JS=<folder with node_modules>) and the
// PlatformIO Arduino core, whose real bootloaders are used.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import assert from 'node:assert/strict';
import {encode, combine, flash, firmwareFor, problem, explain, LIMITS} from '../flash.js';
import {Board, FakePort, SpiScreen} from './avr.mjs';

const here = f => new URL(f, import.meta.url);
const page = fs.readFileSync(here('../index.html'), 'utf8');
const LAMPS = Object.values(eval('(' + /const LAMPS=(\{[\s\S]*?\});/.exec(page)[1] + ')')).flat();
const GAUGES = Object.keys(eval('(' + /const GAUGES=(\{[\s\S]*?\});/.exec(page)[1] + ')'));
const SPI = eval('(' + /const SPI=(\{[\s\S]*?\});/.exec(page)[1] + ')');
const INDEXER = eval('(' + /const INDEXER=(\{[\s\S]*?\});/.exec(page)[1] + ')');
const BOOT = path.join(os.homedir(), '.platformio/packages/framework-arduino-avr/bootloaders/');
const load = fw => ({info: JSON.parse(fs.readFileSync(here(`../bin/${fw}.json`))), bin: new Uint8Array(fs.readFileSync(here(`../bin/${fw}.bin`)))});
function build(board, items) {
  assert.equal(problem(board, items), '');
  const fw = firmwareFor(board, items), {info, bin} = load(fw);
  return {fw, files: combine(fw, bin, info, encode(board, items, LAMPS, GAUGES, info.configSize, SPI[board]))};
}
const led = (lamp, pin, common = 'cathode') => ({kind: 'led', lamp, pin, common});
const servo = (value, pin, lo, hi, a0 = 10, a1 = 170) => ({kind: 'servo', value, pin, lo, hi, a0, a1});

const FUEL = +/CMD_FUEL_FLOW\s*=?\s*(0x\w+)/.exec(fs.readFileSync(here('../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/src/FBAC_Commands.h'), 'utf8'))[1];

// Plays the FBAC PC app
class Pc {
  constructor(board) {
    this.b = board; this.lights = [0, 0, 0, 0]; this.values = {}; this.ded = 'DED LINE'; this.asked = new Set(); this.ack = false; this.on = true;
    board.onByte = c => {
      if (!this.on) return;
      if (c === 0x5a) { this.ack = true; return; }
      this.asked.add(c);
      const u32 = v => [...new Uint8Array(new Uint32Array([v]).buffer)], f32 = v => [...new Uint8Array(new Float32Array([v]).buffer)];
      const d = c === 0x0f ? [0xab] : c === 0x43 ? [2, 0] : c === 0x44 ? this.lights.flatMap(u32) : c === 5 || c === 8 ? [...this.ded.padEnd(120)].map(x => x.charCodeAt(0)) : f32(this.values[c] || 0);
      board.rx.push(0xaa, c, d.length, ...d, (c + d.length + d.reduce((a, x) => a + x, 0)) & 255);
    };
  }
  connect() { const on = () => this.ack || this.asked.has(0x44); for (let i = 0; i < 40 && !on(); i++) { this.b.rx.push(0xa5); this.b.run(100); } assert(on(), 'no handshake'); this.b.run(300); }
}
// Width in microseconds of the next pulse on a pin
function pulse(b, pin) {
  const wait = s => { for (let n = 0; b.pin(pin) !== s; n++) { assert(n < 2e6, 'no servo signal'); b.step(); } return b.cpu.cycles; };
  wait('LOW'); return (-wait('HIGH') + wait('LOW')) / 16;
}

const tests = {
  names() {
    const src = fs.readFileSync(here('../firmware/src/main.cpp'), 'utf8');
    const table = /const Getter LAMPS\[\][^{]*\{([\s\S]*?)\n\};/.exec(src)[1];
    assert.deepEqual([...table.matchAll(/&Bms::\w+,\s*\/\/ (.*)/g)].map(m => m[1].trim()), LAMPS);
    for (const fw of Object.keys(LIMITS)) {
      const {info, bin} = load(fw);
      assert.equal(bin.length, info.size);
      if (!fw.startsWith('esp')) assert.equal(Buffer.from(bin).toString('latin1', info.config, info.config + 8), 'FBACcfg1');
      else {
        const at = {esp32: 0x1000, esp32s2: 0x1000, esp32s3: 0, esp32c3: 0}[fw];
        assert.equal(bin[at], 0xe9, 'bootloader'); assert.equal(bin[0x10000], 0xe9, 'program');
        const pt = Buffer.from(bin).indexOf('fbac', 0x8000); // partition entry: type, subtype, offset, size, name
        assert.equal(Buffer.from(bin).readUInt32LE(pt - 8), info.config);
      }
    }
    assert.match(problem('uno', []), /Add some/);
    assert.match(problem('uno', Array.from({length: 7}, () => servo('Fuel flow', '3', 0, 1))), /6 servo gauges. Remove 1/);
    assert.throws(() => encode('mega', Array.from({length: 4}, () => ({kind: 'strip', pin: '5', leds: Array(64).fill('Hook')})), LAMPS, GAUGES, 512), /room/);
    assert.match(explain(Error('WRONG_ESP ESP32-S3'), 'esp32'), /ESP32-S3 chip/);
  },
  async uno() { // newer bootloader, 115200
    const b = new Board({boot: BOOT + 'optiboot/optiboot_atmega328.hex', bootStart: 0x7e00});
    b.devices.add(0x20);
    const {fw, files} = build('uno', [led('Master Caution', '4'), led('Missile Launch', '5', 'anode'), {kind: 'pcf', id: 9, addr: '0x20'}, led('Nose Gear Down', 'x9.3', 'anode'), servo('Engine RPM', '9', 0, 100)]);
    assert.equal(fw, 'atmega328_noscreen');
    const port = new FakePort(b), seen = [];
    assert.equal(await flash({port, fw, files, progress: s => { if (seen.at(-1) !== s) seen.push(s); }}), 'ok');
    assert.deepEqual(seen, ['Writing', 'Checking', 'Starting']);
    assert.equal(port.opens[0], 115200);
    assert.deepEqual(b.prog.slice(0, files[0].data.length), files[0].data);
    port.on = false;
    live(b);
  },
  async nano() { // older bootloader, 57600
    const b = new Board({boot: BOOT + 'atmega/ATmegaBOOT_168_atmega328.hex', bootStart: 0x7800});
    const {fw, files} = build('nano', [led('Hook', 'A0')]);
    const port = new FakePort(b);
    assert.equal(await flash({port, fw, files, progress() {}}), 'ok');
    assert.equal(port.opens.filter(x => x === 57600).length, 1);
    assert.deepEqual(b.prog.slice(0, files[0].data.length), files[0].data);
    // A Mega image must be refused, and nothing written
    const before = b.prog.slice();
    await assert.rejects(flash({port, fw: 'mega2560', files, progress() {}}), /NO_BOOTLOADER/);
    assert.deepEqual(b.prog, before);
    port.on = false;
  },
  async mega() {
    const b = new Board({mega: true, boot: BOOT + 'stk500v2/stk500boot_v2_mega2560.hex', bootStart: 0x3e000});
    const {fw, files} = build('mega', [led('Master Caution', '13'), led('Hook', '12', 'anode')]);
    const port = new FakePort(b);
    assert.equal(await flash({port, fw, files, progress() {}}), 'ok');
    assert.deepEqual(b.prog.slice(0, files[0].data.length), files[0].data);
    port.on = false;
    const pc = new Pc(b), st = n => ['LOW', 'HIGH'][b.ports.B.pinState(n)];
    b.reset(); b.run(4500); pc.connect();
    assert.deepEqual([st(7), st(6)], ['LOW', 'HIGH']);
    pc.lights[0] = 0x1 | 0x08000000; b.run(200);
    assert.deepEqual([st(7), st(6)], ['HIGH', 'LOW']);
  },
  async start() { // connecting must work however long the chip takes to start
    const kinds = {
      uno: ['atmega328_spi', {boot: BOOT + 'optiboot/optiboot_atmega328.hex', bootStart: 0x7e00}],
      nano: ['atmega328', {boot: BOOT + 'atmega/ATmegaBOOT_168_atmega328.hex', bootStart: 0x7800}],
      mega: ['mega2560', {mega: true, boot: BOOT + 'stk500v2/stk500boot_v2_mega2560.hex', bootStart: 0x3e000}]};
    for (const [name, [fw, opts]] of Object.entries(kinds)) for (let startup = 0; startup <= 300; startup += 20) {
      const port = new FakePort(new Board({...opts, startup}));
      await assert.rejects(flash({port, fw, files: [{address: 0, data: new Uint8Array(256)}], progress() { throw Error('connected'); }}), /connected/, `${name}, ${startup} ms`);
      port.on = false;
    }
  },
  // DEDuino's parts. SHOTS=<folder> saves what the screens show.
  deduino() {
    const parts = board => [...['DED', 'Fuel flow', 'PFL'].map(show => ({kind: 'spi', show, chip: 'SSD1306', pin: SPI[board].cs[show]})),
      {kind: 'pcf', id: 9, addr: '0x20'}, ...Object.entries(INDEXER).map(([n, l]) => led(l, 'x9.' + n, 'anode'))];
    const at = {uno: {8: ['B', 0], 7: ['D', 7], 6: ['D', 6], 9: ['B', 1]}, mega: {53: ['B', 0], 47: ['L', 2], 46: ['L', 3], 49: ['L', 0]}};
    for (const [board, chip, flip] of [['uno', 'SSD1306', ''], ['uno', 'SH1106', '1'], ['mega', 'SSD1306', '1'], ['mega', 'SH1106', '']]) {
      const items = parts(board), upside = shot => { if (flip) shot.px.reverse(); return shot; };
      items[1].chip = chip; items.slice(0, 3).forEach(i => i.flip = flip);
      if (board === 'uno') items.push(led('Hook', '10'), led('Hook', '5')); // 10 is the SPI unit's own select pin
      const {fw, files} = build(board, items), b = new Board({mega: board === 'mega', flash: files[0].data});
      assert.equal(fw, board === 'uno' ? 'atmega328_spi' : 'mega2560');
      b.devices.add(0x20);
      const [ded, ff, pfl] = b.spiScreens = items.slice(0, 3).map(i => new SpiScreen(i.show === 'Fuel flow' ? i.chip : 'SSD1322', at[board][i.pin], at[board][SPI[board].dc]));
      const pc = new Pc(b), save = (s, n) => process.env.SHOTS && s.save(`${process.env.SHOTS}/${board}_${chip}${flip}_${n}.pbm`);
      b.run(2000); save(ded, 'test');
      assert(ded.box() && ff.box() && pfl.box(), 'light test text');
      b.run(2500); pc.connect();
      pc.ded = ['  UHF  292.30   STPT  2  ', '                        ', '  VHF  122.10   10:42:13', '                        ', 'M1 3 C  6400   MAN  T 75X'].map(l => l.slice(0, 24)).join('');
      pc.values[FUEL] = 12340; pc.lights[0] = 0; b.run(1500);
      [ded, ff, pfl].forEach(upside);
      ['ded', 'ff', 'pfl'].forEach((n, k) => save([ded, ff, pfl][k], n));
      const [x0, y0, x1, y1] = ded.box();
      assert(x0 >= 8 && x1 <= 248 && y0 >= 0 && y1 <= 63 && y1 > 50 && x1 > 200, `DED text at ${ded.box()}`);
      assert.deepEqual(pfl.px, ded.px);
      const quiet = ded.bytes; b.run(500); assert.equal(ded.bytes, quiet, 'redrawn only on change');
      if (process.env.SHOTS) { // how long one new DED line takes
        pc.ded = pc.ded.replace('292', '305'); let ms = 0, n = ded.bytes; while (ded.bytes < n + 9000 && ms < 2000) { b.run(5); ms += 5; } console.log(`  ${board}: DED updated in ${ms} ms`);
      }
      pc.lights = [0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff]; b.run(600);
      assert.equal(b.i2c.filter(m => m.addr === 0x20).at(-1).data[0], 0x18, 'indexer lights on P0-P2 and P5-P7');
      if (board === 'uno') assert.deepEqual([b.pin(10), b.pin(5)], ['HIGH', 'HIGH']);
    }
    assert.match(problem('uno', [...parts('uno'), servo('FTIT', '3', 0, 1)]), /only has memory/);
    assert.equal(problem('mega', [...parts('mega'), servo('FTIT', '3', 0, 1)]), '');
    // The most an Uno can hold next to three screens
    memory([...parts('uno').slice(0, 3), ...[1, 2, 3, 4].flatMap(p => [{kind: 'pcf', id: p, addr: '0x2' + p}, ...Array.from({length: 8}, (_, n) => led(LAMPS[p * 8 + n], `x${p}.${n}`, 'anode'))]), ...['2', '3', '4', '5', '10', 'A0', 'A1', 'A2', 'A3'].map((p, n) => led(LAMPS[n], p))], 'uno');
  },
  full() { // the most an Uno can hold, to see how close memory gets
    const F = p => Array.from({length: 8}, (_, n) => led(LAMPS[(p * 8 + n) % LAMPS.length], `x${p}.${n}`, 'anode'));
    const items = [{kind: 'screen', chip: 'SH1106', addr: '0x3C', show: 'DED'}, {kind: 'strip', pin: '6', leds: LAMPS.slice(0, LIMITS.atmega328.leds)},
      ...['3', '5', '7', '8', '9', '10'].map((p, n) => servo(GAUGES[n], p, 0, 100)), ...[1, 2, 3, 4].flatMap(p => [{kind: 'pcf', id: p, addr: '0x2' + p}, ...F(p)]), ...['2', '4', '11', '12', '13', 'A0', 'A1', 'A2', 'A3'].map((p, n) => led(LAMPS[n + 30], p))];
    memory(items, 'uno');
    memory([{kind: 'strip', pin: '6', leds: Array(64).fill('Hook')}, ...items.slice(2)], 'uno');
  },
};
function memory(items, board) {
  const {fw, files} = build(board, items), b = new Board({flash: files[0].data});
  [0x3c, 0x21, 0x22, 0x23, 0x24].forEach(a => b.devices.add(a));
  b.cpu.data.fill(0xc5, 0x100, 0x880);
  const pc = new Pc(b);
  b.run(2200); pc.connect();
  pc.lights = [0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff]; pc.ded = 'W'.repeat(120); b.run(1500);
  let best = 0, run = 0;
  for (let a = 0x100; a < 0x900; a++) { run = b.cpu.data[a] === 0xc5 ? run + 1 : 0; best = Math.max(best, run); }
  console.log(`  ${fw}: ${best} bytes never touched`);
  if (items[0].kind === 'screen') assert(b.i2c.filter(m => m.addr === 0x3c).length > 100, 'screen was drawn');
  assert(b.i2c.filter(m => m.addr === 0x21).at(-1).data[0] !== 0xff, 'expander LEDs lit');
  assert(best >= 60, 'too little memory left');
}
function live(b) {
  const pc = new Pc(b);
  b.run(1); b.reset(); 
  const last = () => b.i2c.filter(m => m.addr === 0x20).at(-1).data[0];
  let tested = false; // light test: everything on
  for (let i = 0; i < 60 && !tested; i++) { b.run(50); tested = b.pin(4) === 'HIGH' && b.pin(5) === 'LOW' && last() === 0xf7; }
  assert(tested, 'light test');
  b.run(2500);
  assert.deepEqual([b.pin(4), b.pin(5), last()], ['LOW', 'HIGH', 0xff]);
  pc.connect();
  pc.lights = [1, 2, 0x10000, 0]; pc.values[0x12] = 50; b.run(200);
  assert.deepEqual([b.pin(4), b.pin(5), last()], ['HIGH', 'LOW', 0xf7]);
  const mid = 544 + 90 * 1856 / 180, got = pulse(b, 9);
  assert(Math.abs(got - mid) < 12, `servo at ${got}, expected ${mid}`);
  pc.lights[3] = 0x10; // BMS says the launch light flashes
  const seen = new Set(); for (let i = 0; i < 20; i++) { b.run(50); seen.add(b.pin(5)); }
  assert.equal(seen.size, 2);
  pc.on = false; b.run(3000); // PC app closed
  assert.deepEqual([b.pin(4), b.pin(5), last()], ['LOW', 'HIGH', 0xff]);
}

for (const name of process.argv[2] ? [process.argv[2]] : Object.keys(tests)) {
  const t = Date.now();
  await tests[name]();
  console.log(`PASS ${name} (${((Date.now() - t) / 1000).toFixed(1)} s)`);
}
process.exit(0);
