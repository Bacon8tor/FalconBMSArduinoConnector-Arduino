// Several simulated Unos on one I2C bus. avr8js only has the master half of the
// chip's I2C hardware, so this replaces it with both halves, byte by byte, with
// the status codes from the ATmega328P datasheet.
import {Board, readHex} from '../../web-flasher/test/avr.mjs';

const [TWBR, TWSR, TWAR, TWDR, TWCR] = [0xb8, 0xb9, 0xba, 0xbb, 0xbc];
const INT = 0x80, EA = 0x40, STA = 0x20, STO = 0x10, EN = 0x04;
const irq = {address: 0x30, flagRegister: TWCR, flagMask: INT, enableRegister: TWCR, enableMask: 1, constant: true};

class Twi {
  constructor(bus, board) {
    this.bus = bus; this.cpu = board.cpu; this.d = board.cpu.data; this.holding = false;
    this.d[TWSR] = 0xf8;
    this.cpu.writeHooks[TWCR] = v => { this.control(v); return true; };
  }
  get bit() { return 16 + 2 * this.d[TWBR]; }
  raise(status) { this.d[TWSR] = status; this.holding = true; this.cpu.setInterruptFlag(irq); }
  control(v) {
    if (v & INT || !(v & EN)) { this.cpu.clearInterrupt(irq); this.holding = false; }
    this.d[TWCR] = v & ~INT | (this.holding ? INT : 0);
    this.cpu.updateInterruptEnable(irq, this.d[TWCR]);
    const bus = this.bus;
    if (!(v & EN)) { if (bus.master === this) bus.abort(); if (bus.slave === this) bus.slave = null; return; }
    if (!(v & INT)) return;
    if (v & STA) bus.start(this);
    else if (bus.master === this) v & STO ? bus.stop() : bus.next(v);
    else if (v & STO) this.d[TWCR] &= ~STO;
  }
}

export class Bus {
  constructor() { this.boards = []; this.now = 0; this.events = []; this.corrupt = b => b; this.stuck = false; this.bytes = 0; }
  add(hex) { const b = {hex}; this.boards.push(b); this.power(b, true); return b; }
  power(b, on) {
    if (b.twi && this.master === b.twi) this.abort();
    if (b.twi && this.slave === b.twi) this.slave = null;
    b.on = on;
    if (!on) return;
    const sim = new Board({flash: readHex(b.hex, 0x8000)});
    b.twi = new Twi(this, sim); b.start = this.now; b.sim = sim;
    b.text = ''; sim.onByte = c => { b.onByte ? b.onByte(c) : b.text += String.fromCharCode(c); };
  }
  time(b) { return b.start + b.sim.cpu.cycles; }
  // fn returns false while the slave is holding the clock line
  after(bits, fn) { this.events.push({at: this.time(this.boards.find(b => b.twi === this.master)) + bits * this.master.bit, fn}); }
  abort() { this.master = null; this.events = []; }
  start(twi) {
    const again = this.master === twi;
    this.master = twi;
    this.after(1, () => {
      if (this.slave?.holding) return false;
      this.slave?.raise(0xa0); this.slave = null;
      this.phase = 'address'; twi.raise(again ? 0x10 : 0x08);
    });
  }
  stop() {
    const m = this.master;
    this.after(1, () => {
      if (this.slave?.holding) return false;
      this.slave?.raise(0xa0);
      m.d[TWCR] &= ~STO; m.d[TWSR] = 0xf8; this.slave = this.master = null;
    });
  }
  next(v) {
    const m = this.master, out = m.d[TWDR];
    this.after(9, () => {
      const s = this.slave;
      if (this.phase === 'address') {
        const hit = this.boards.find(b => b.on && b.twi !== m && (b.twi.d[TWCR] & EN) && b.twi.d[TWAR] >> 1 === out >> 1)?.twi;
        if (hit?.holding) return false;
        const read = out & 1, ok = hit && hit.d[TWCR] & EA;
        this.phase = read ? 'read' : 'write';
        if (ok) { this.slave = hit; hit.raise(read ? 0xa8 : 0x60); }
        return m.raise(read ? (ok ? 0x40 : 0x48) : (ok ? 0x18 : 0x20));
      }
      if (s?.holding) return false;
      this.bytes++;
      const ack = s && s.d[TWCR] & EA;
      if (this.phase === 'write') {
        if (s) { s.d[TWDR] = this.corrupt(out); s.raise(ack ? 0x80 : 0x88); if (!ack) this.slave = null; }
        return m.raise(ack ? 0x28 : 0x30);
      }
      m.d[TWDR] = s ? this.corrupt(s.d[TWDR]) : 0xff; // nobody drives the line: it reads high
      const more = v & EA;
      if (s) { s.raise(!more ? 0xc0 : ack ? 0xb8 : 0xc8); if (!more || !ack) this.slave = null; }
      m.raise(more ? 0x50 : 0x58);
    });
  }
  // Always advances the board that is furthest behind
  run(ms, until) {
    const end = this.now + ms * 16000;
    let look = this.now;
    while (this.now < end) {
      let low = null, t = Infinity;
      for (const b of this.boards) if (b.on && this.time(b) < t) { low = b; t = this.time(b); }
      this.now = t;
      if (this.events.length && t >= this.events[0].at && !this.stuck) {
        const e = this.events.shift();
        if (e.fn() === false) { e.at = t + 16; this.events.unshift(e); }
      }
      low.sim.step();
      if (until && t >= look) { look = t + 320; if (until()) return true; } // every 20 us
    }
    return false;
  }
}
