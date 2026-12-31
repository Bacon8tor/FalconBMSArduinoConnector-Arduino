// Writes the prebuilt firmware plus the user's settings to a board over Web Serial.

const sleep = ms => new Promise(r => setTimeout(r, ms));
const hex = bytes => [...bytes].map(b => b.toString(16).padStart(2, '0')).join(' ');

// What each firmware build can run. strips = LED strips, leds = LEDs on each strip.
export const LIMITS = {
  atmega328: {servos: 6, strips: 1, leds: 16},
  atmega328_noscreen: {servos: 6, strips: 1, leds: 64},
  atmega328_spi: {servos: 0, strips: 0, leds: 0},
  mega2560: {servos: 12, strips: 4, leds: 64},
  esp32: {servos: 6, strips: 2, leds: 64}, esp32s3: {servos: 6, strips: 2, leds: 64},
  esp32c3: {servos: 6, strips: 2, leds: 64}, esp32s2: {servos: 6, strips: 2, leds: 64},
};
const FIRMWARE = {uno: 'atmega328', nano: 'atmega328', mega: 'mega2560', esp32: 'esp32', esp38: 'esp32', s3: 'esp32s3', c3: 'esp32c3', s2: 'esp32s2'};
const CHIP = {esp32: 'ESP32', esp32s3: 'ESP32-S3', esp32c3: 'ESP32-C3', esp32s2: 'ESP32-S2'};

export function firmwareFor(board, items) {
  const fw = FIRMWARE[board];
  const has = k => items.some(i => i.kind === k);
  return fw !== 'atmega328' || has('screen') && !has('spi') ? fw : has('spi') ? 'atmega328_spi' : 'atmega328_noscreen';
}

// Why this set of parts can't run on the board, or '' if it can.
export function problem(board, items) {
  if (!items.length) return 'Add some hardware first.';
  const fw = firmwareFor(board, items);
  if (fw === 'atmega328_spi' && items.some(i => ['screen', 'servo', 'strip'].includes(i.kind)))
    return 'With SPI screens, an Uno or Nano only has memory left for LEDs and expanders. Remove the I2C screen, servos and LED strips, or use a Mega or ESP32.';
  const max = LIMITS[fw], count = k => items.filter(i => i.kind === k);
  const over = (n, m, what) => `This board can run ${m} ${what}. Remove ${n - m}.`;
  if (count('servo').length > max.servos) return over(count('servo').length, max.servos, 'servo gauges');
  if (count('strip').length > max.strips) return over(count('strip').length, max.strips, max.strips > 1 ? 'LED strips' : 'LED strip');
  if (count('strip').some(s => s.leds.length > max.leds)) return `This board can run ${max.leds} LEDs on a strip${count('screen').length && max.leds < 64 ? ' when it also has a screen' : ''}.`;
  return '';
}

// ---- Settings block. The format is described in firmware/src/main.cpp. ----

const COLOUR = {amber: 0, red: 1, green: 2, blue: 3, white: 4};
const GREEN = ['AOA On Speed', 'Refuel AR/NWS', 'CMDS Go', 'Dispense Ready', 'Nose Gear Down', 'Left Gear Down', 'Right Gear Down', 'EPU Run', 'JFS Run',
  'Handoff', 'Priority Mode', 'Naval', 'Unknown', 'Target Sep', 'Aux Search', 'Aux Activity', 'Aux Low', 'Aux Power'];
const RED = ['Master Caution', 'Engine Fire', 'HYD/Oil Press', 'FLCS', 'Canopy', 'T/O Landing Config', 'Oxy Low (brow)', 'TF Fail', 'AOA Above', 'Missile Launch', 'Gear Handle'];
const colourOf = l => l === 'Master Caution' ? COLOUR.amber : l === 'Refuel RDY' ? COLOUR.blue : GREEN.includes(l) ? COLOUR.green : RED.includes(l) ? COLOUR.red : COLOUR.amber;

export function crc16(data) {
  let crc = 0xffff;
  for (const x of data) {
    crc ^= x << 8;
    for (let b = 0; b < 8; b++) crc = (crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1) & 0xffff;
  }
  return crc;
}

// lamps and gauges are the page's names, in the firmware's order. spi holds the
// pins this board's SPI screens share.
export function encode(board, items, lamps, gauges, size, spi) {
  const lamp = name => {
    if (!name) return 0x80;
    const n = lamps.indexOf(name);
    if (n < 0) throw Error(`Unknown light: ${name}`);
    return 0x81 + n;
  };
  const pin = p => {
    const n = p[0] === 'A' ? (board === 'mega' ? 54 : 14) + +p.slice(1) : +p;
    if (!Number.isInteger(n) || n < 0 || n > 69) throw Error(`Bad pin: ${p}`);
    return n;
  };
  const out = [], add = (type, data) => out.push(type, data.length, ...data);
  const float = v => [...new Uint8Array(new Float32Array([v]).buffer)];
  for (const i of items) {
    if (i.kind === 'led' && i.pin[0] !== 'x') add(1, [pin(i.pin), i.common === 'anode' ? 1 : 0, lamp(i.lamp)]);
    if (i.kind === 'pcf') add(2, [parseInt(i.addr, 16), ...Array.from({length: 8}, (_, n) => lamp((items.find(l => l.kind === 'led' && l.pin === `x${i.id}.${n}`) || {}).lamp))]);
    if (i.kind === 'strip') add(3, [pin(i.pin), 64, ...i.leds.flatMap(l => [lamp(l), colourOf(l)])]);
    if (i.kind === 'servo') {
      const g = gauges.indexOf(i.value);
      if (g < 0) throw Error(`Unknown gauge: ${i.value}`);
      add(4, [pin(i.pin), g, Math.round(i.a0), Math.round(i.a1), ...float(i.lo), ...float(i.hi)]);
    }
    if (i.kind === 'screen') add(5, [parseInt(i.addr, 16), ['SSD1306', 'SSD1309', 'SH1106'].indexOf(i.chip), i.show === 'PFL' ? 1 : 0]);
    if (i.kind === 'spi') {
      const show = ['DED', 'PFL', 'Fuel flow'].indexOf(i.show);
      add(6, [show < 2 ? 0 : i.chip === 'SH1106' ? 2 : 1, show, pin(i.pin), pin(spi.dc), i.rst ? pin(i.rst) : 255, i.flip ? 1 : 0, pin(spi.sck), pin(spi.mosi)]);
    }
  }
  if (out.length + 12 > size) throw Error('That is more hardware than this board has room for. Remove some parts.');
  const crc = crc16(out), block = new Uint8Array(size).fill(0xff);
  block.set([...'FBACcfg1'].map(c => c.charCodeAt(0)));
  block.set([out.length & 255, out.length >> 8, crc & 255, crc >> 8, ...out], 8);
  // The Mega's bootloader drops into a debug menu if it receives "!!!"
  for (let i = 0; i + 2 < block.length; i++)
    if (block[i] === 33 && block[i + 1] === 33 && block[i + 2] === 33) throw Error('The needle values can\'t be sent to this board. Change one of them slightly.');
  return block;
}

// ---- Serial link ----

class Link {
  constructor(port) { this.port = port; this.buf = []; this.wake = null; }
  async open(baudRate) {
    await this.port.open({baudRate, bufferSize: 4096});
    this.closing = false;
    this.lost = null;
    this.buf = [];
    this.writer = this.port.writable.getWriter();
    this.loop = this.pump();
  }
  async pump() {
    while (!this.closing && this.port.readable) {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          const {value, done} = await this.reader.read();
          if (done) break;
          this.buf.push(...value);
          if (this.wake) this.wake();
        }
      } catch (e) { // noise while the board resets is normal; a missing port isn't
        if (e.name === 'NetworkError') { this.lost = e; this.closing = true; if (this.wake) this.wake(); }
      } finally { this.reader.releaseLock(); }
    }
  }
  async close() {
    this.closing = true;
    try { await this.reader.cancel(); } catch {}
    await this.loop;
    this.writer.releaseLock();
    try { await this.port.close(); } catch {}
  }
  write(bytes) { return this.writer.write(new Uint8Array(bytes)); }
  async read(n, timeout) {
    const end = Date.now() + timeout;
    while (this.buf.length < n) {
      if (this.lost) throw this.lost;
      const left = end - Date.now();
      if (left <= 0) throw Error('timeout');
      await new Promise(r => { this.wake = r; setTimeout(r, left); });
      this.wake = null;
    }
    return this.buf.splice(0, n);
  }
  async signals(on) { await this.port.setSignals({dataTerminalReady: on, requestToSend: on}); }
  // Restarts an Arduino into its bootloader
  async reset() {
    await this.signals(false);
    await sleep(250);
    await this.signals(true);
    await sleep(60);
    this.buf = [];
  }
}

// ---- Uno and Nano: STK500 v1 ----

async function stk1(link, cmd, reply = 0, timeout = 1000) {
  await link.write([...cmd, 0x20]);
  const r = await link.read(reply + 2, timeout);
  if (r[0] !== 0x14 || r[reply + 1] !== 0x10) throw Error(`unexpected reply ${hex(r)}`);
  return r.slice(1, -1);
}

// The bootloader blinks for about half a second before it reads anything, and the
// chip only holds three bytes meanwhile. A second hello sent too soon loses its
// end, which garbles the next command. So: one hello, a long wait, and a fresh
// start if anything goes wrong before the chip is known.
async function connect328(link) {
  for (const [baud, wait] of [[115200, 240], [57600, 240], [115200, 400], [57600, 400]]) { // 57600 is the older Nano bootloader
    await link.open(baud);
    await link.reset();
    await sleep(wait);
    for (let i = 0; i < 3; i++) {
      try {
        link.buf = [];
        await stk1(link, [0x30], 0, 500);
        await sleep(30); // late answers to earlier tries
        link.buf = [];
        return await stk1(link, [0x75], 3);
      } catch (e) { if (link.lost) throw e; }
    }
    await link.close();
  }
  throw Error('NO_BOOTLOADER');
}

async function flash328(link, image, progress) {
  const sig = await connect328(link);
  if (sig[0] !== 0x1e || sig[1] !== 0x95) throw Error('WRONG_CHIP');
  await stk1(link, [0x50]);
  const at = a => stk1(link, [0x55, a >> 1 & 255, a >> 9]);
  await pages(image, 128, progress,
    async (a, page) => { await at(a); await stk1(link, [0x64, 0, 128, 0x46, ...page], 0, 2000); },
    async a => { await at(a); return stk1(link, [0x74, 0, 128, 0x46], 128, 2000); });
  await stk1(link, [0x51]);
}

// ---- Mega: STK500 v2 ----

async function stk2(link, body, timeout = 1000) {
  const seq = link.seq = (link.seq || 0) + 1 & 255;
  const msg = [0x1b, seq, body.length >> 8, body.length & 255, 0x0e, ...body];
  await link.write([...msg, msg.reduce((a, b) => a ^ b)]);
  const head = await link.read(5, timeout);
  if (head[0] !== 0x1b || head[1] !== seq || head[4] !== 0x0e) throw Error(`unexpected reply ${hex(head)}`);
  const rest = await link.read((head[2] << 8 | head[3]) + 1, timeout);
  if ([...head, ...rest].reduce((a, b) => a ^ b) !== 0) throw Error('damaged reply');
  if (rest[0] !== body[0] || rest[1] !== 0) throw Error(`command ${hex([body[0]])} failed`);
  return rest.slice(2, -1);
}

async function flash2560(link, image, progress) {
  await link.open(115200);
  await link.reset();
  let ok = false;
  for (let i = 0; i < 8 && !ok; i++) {
    try { link.buf = []; await stk2(link, [0x01], 300); ok = true; } catch (e) { if (link.lost) throw e; }
  }
  if (!ok) throw Error('NO_BOOTLOADER');
  const sig = [];
  for (let i = 0; i < 3; i++) sig.push((await stk2(link, [0x1b, 4, 0x30, 0, i, 0]))[0]);
  if (hex(sig) !== '1e 98 01') throw Error('WRONG_CHIP');
  await stk2(link, [0x10, 0xc8, 0x64, 0x19, 0x20, 0, 0x53, 3, 0xac, 0x53, 0, 0]);
  const at = a => stk2(link, [0x06, 0, a >> 17 & 255, a >> 9 & 255, a >> 1 & 255]);
  await pages(image, 256, progress,
    async (a, page) => { await at(a); await stk2(link, [0x13, 1, 0, 0xc1, 0x0a, 0x40, 0x4c, 0x20, 0, 0, ...page], 2000); },
    async a => { await at(a); return (await stk2(link, [0x14, 1, 0, 0x20], 2000)).slice(0, 256); });
  await stk2(link, [0x11, 1, 1]);
}

async function pages(image, size, progress, write, read) {
  const n = Math.ceil(image.length / size), page = i => {
    const p = new Uint8Array(size).fill(0xff);
    p.set(image.subarray(i * size, (i + 1) * size));
    return p;
  };
  for (let i = 0; i < n; i++) { await write(i * size, page(i)); progress('Writing', (i + 1) / n); }
  for (let i = 0; i < n; i++) {
    const got = await read(i * size), want = page(i);
    if (want.some((b, k) => b !== got[k])) throw Error('VERIFY');
    progress('Checking', (i + 1) / n);
  }
}

// ---- ESP32 family: Espressif's esptool-js ----

async function flashEsp(port, fw, files, progress, log) {
  const {ESPLoader, Transport} = await import('./vendor/esptool-js-0.8.1.js');
  const transport = new Transport(port, false);
  try {
    const loader = new ESPLoader({transport, baudrate: 460800, terminal: {clean() {}, write: log, writeLine: log}});
    try { await loader.main(); } catch (e) { log(String(e)); throw e.name === 'InvalidStateError' || e.name === 'NetworkError' || /open serial port/i.test(e.message) ? e : Error('NO_BOOTLOADER'); }
    if (loader.chip.CHIP_NAME !== CHIP[fw]) throw Error(`WRONG_ESP ${loader.chip.CHIP_NAME}`);
    const total = files.reduce((n, f) => n + f.data.length, 0);
    await loader.writeFlash({fileArray: files, flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false, compress: true,
      reportProgress: (i, done) => progress('Writing', Math.min(1, (files.slice(0, i).reduce((n, f) => n + f.data.length, 0) + done) / total))}); // checks each file's MD5
    await loader.after('hard_reset');
  } finally { try { await transport.disconnect(); } catch {} }
}

// ---- Asks the new program to answer, the way the FBAC PC app does ----

// Quiet at first: bytes sent too early keep the Mega in its bootloader.
async function answers(link) {
  await sleep(2500);
  const end = Date.now() + 9000;
  while (Date.now() < end) {
    link.buf = [];
    await link.write([0xa5]);
    await sleep(300);
    if (link.buf.includes(0x5a)) return true;
  }
  return false;
}

// Puts firmware and settings together: one image for AVR, two files for ESP32.
export function combine(fw, bin, info, block) {
  if (CHIP[fw]) return [{address: 0, data: bin}, {address: info.config, data: block}];
  const image = bin.slice();
  image.set(block, info.config);
  return [{address: 0, data: image}];
}

export async function getFirmware(fw) {
  const get = async f => {
    const r = await fetch(new URL(`bin/${f}`, import.meta.url), {cache: 'no-cache'});
    if (!r.ok) throw Error(`Couldn't load ${f}.`);
    return r;
  };
  const [info, bin] = await Promise.all([get(`${fw}.json`).then(r => r.json()), get(`${fw}.bin`).then(r => r.arrayBuffer())]);
  if (bin.byteLength !== info.size) throw Error(`${fw}.bin is incomplete.`);
  return {info, bin: new Uint8Array(bin)};
}

const HELP = {
  NO_BOOTLOADER: {
    avr: 'The board didn\'t answer. Check that you picked the right board and port, and that nothing is wired to pins 0 and 1.',
    esp: 'The board didn\'t answer. Hold its BOOT button, click Flash board, and let go once writing starts.',
    esp32s2: 'The board isn\'t in flashing mode. Hold 0, tap RST, let go of 0, then click Flash board and pick the port again.'},
  VERIFY: 'What was written doesn\'t match. Try again, with a different USB cable if it keeps happening.',
};
export function explain(e, fw) {
  const m = e.message || String(e);
  if (m === 'NO_BOOTLOADER') return HELP.NO_BOOTLOADER[fw] || HELP.NO_BOOTLOADER[CHIP[fw] ? 'esp' : 'avr'];
  if (m === 'VERIFY') return HELP.VERIFY;
  if (m === 'WRONG_CHIP') return 'This is a different board from the one you chose. Nothing was written.';
  if (m.startsWith('WRONG_ESP')) return `This board has an ${m.slice(10)} chip, which isn't the one you chose. Nothing was written.`;
  if (e.name === 'InvalidStateError' || /open serial port/i.test(m)) return 'The port is in use. Close the FBAC PC app, serial monitors and anything else using the board, then try again.';
  if (e.name === 'NetworkError') return 'The connection to the board was lost. Unplug it, plug it back in and try again.';
  if (/^(timeout|unexpected reply|damaged reply)/.test(m)) return 'The board stopped answering partway through. Click Flash board to try again. If it keeps happening, try another USB cable or port.';
  return `Flashing stopped: ${m}`;
}

// Flashes the board. Returns 'ok', 'silent' (written, but the program didn't answer) or 'press-reset'.
export async function flash({port, fw, files, progress, log = () => {}}) {
  const link = new Link(port);
  try {
    if (CHIP[fw]) {
      await flashEsp(port, fw, files, progress, log);
      if (fw === 'esp32s2') return 'press-reset'; // its USB port only comes back after a reset
      await sleep(1000);
      await link.open(115200);
      await link.signals(false);
    } else if (fw === 'mega2560') await flash2560(link, files[0].data, progress);
    else await flash328(link, files[0].data, progress);
    progress('Starting', 1);
    if (!CHIP[fw]) { await link.close(); await link.open(115200); } // the old Nano bootloader ran at 57600
    return await answers(link) ? 'ok' : 'silent';
  } finally { if (link.writer) await link.close().catch(() => {}); }
}
