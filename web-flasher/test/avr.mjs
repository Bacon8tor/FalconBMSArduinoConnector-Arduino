// A simulated Uno/Nano or Mega with the real Arduino bootloaders, behind a fake
// Web Serial port. Used by check.mjs.
import {createRequire} from 'node:module';
import fs from 'node:fs';
const require = createRequire(process.env.AVR8JS ? process.env.AVR8JS + '/' : import.meta.url);
const A = require('avr8js');

export function readHex(file, size) {
  const out = new Uint8Array(size).fill(0xff);
  let base = 0;
  for (const line of fs.readFileSync(file, 'utf8').trim().split(/\r?\n/)) {
    const b = Buffer.from(line.slice(1), 'hex');
    if (b[3] === 2) base = b.readUInt16BE(4) << 4;
    else if (b[3] === 4) base = b.readUInt16BE(4) << 16;
    else if (b[3] === 0) out.set(b.subarray(4, 4 + b[0]), base + b.readUInt16BE(1));
  }
  return out;
}

export class Board {
  constructor({mega = false, boot, bootStart = 0, flash, startup = 65}) {
    this.mega = mega;
    this.startup = startup; // ms the chip waits after a reset before running
    this.size = mega ? 0x40000 : 0x8000;
    this.page = mega ? 256 : 128;
    this.prog = new Uint8Array(this.size).fill(0xff);
    if (flash) this.prog.set(flash);
    if (boot) this.prog.set(readHex(boot, this.size).subarray(bootStart), bootStart);
    this.bootStart = bootStart;
    this.buffer = new Uint8Array(this.page).fill(0xff);
    this.onByte = () => {};
    this.rx = [];
    this.i2c = [];
    this.devices = new Set();
    this.baud = 115200;
    this.reset();
  }
  reset(watchdog = false) {
    const cpu = this.cpu = new A.CPU(new Uint16Array(this.prog.buffer), this.mega ? 8192 + 256 : 2048);
    if (this.mega) cpu.pc22Bits = true;
    cpu.pc = this.bootStart / 2;
    cpu.data[0x54] = watchdog ? 8 : 2; // MCUSR
    this.minSP = 0xffff;
    this.asleep = watchdog ? 0 : this.startup;
    this.clock = new A.AVRClock(cpu, 16e6);
    const t0 = {...A.timer0Config}, t1 = {...A.timer1Config}, t2 = {...A.timer2Config}, us = {...A.usart0Config}, tw = {...A.twiConfig};
    const L = 'BCD';
    this.ports = {};
    for (const l of L) this.ports[l] = new A.AVRIOPort(cpu, A[`port${l}Config`]);
    if (this.mega) { // vector addresses differ
      Object.assign(t0, {captureInterrupt: 0, compAInterrupt: 0x2a, compBInterrupt: 0x2c, ovfInterrupt: 0x2e});
      Object.assign(t1, {captureInterrupt: 0x20, compAInterrupt: 0x22, compBInterrupt: 0x24, compCInterrupt: 0x26, ovfInterrupt: 0x28});
      Object.assign(us, {rxCompleteInterrupt: 0x32, dataRegisterEmptyInterrupt: 0x34, txCompleteInterrupt: 0x36});
      tw.twiInterrupt = 0x4e;
    }
    this.timers = [new A.AVRTimer(cpu, t0), new A.AVRTimer(cpu, t1), new A.AVRTimer(cpu, t2)];
    this.usart = new A.AVRUSART(cpu, us, 16e6);
    this.fifo = []; this.nextByte = 0;
    const status = cpu.writeHooks[0xc0]; // avr8js forgets a waiting byte when UCSR0A is written; the chip doesn't
    cpu.writeHooks[0xc0] = (v, old, ...x) => { const keep = cpu.data[0xc0] & 0xa0; status(v, old, ...x); cpu.data[0xc0] |= keep; return true; };
    this.usart.onByteTransmit = b => { if (Math.abs(this.usart.baudRate / this.baud - 1) < 0.05) this.onByte(b); };
    this.twi = new A.AVRTWI(cpu, tw, 16e6);
    const twi = this.twi, self = this;
    let msg = null;
    twi.eventHandler = {
      start() { twi.completeStart(); },
      stop() { if (msg) self.i2c.push(msg); msg = null; twi.completeStop(); },
      connectToSlave(addr) { const ok = self.devices.has(addr); msg = ok ? {addr, data: []} : null; twi.completeConnect(ok); },
      writeByte(v) { if (msg) msg.data.push(v); twi.completeWrite(true); },
      readByte() { twi.completeRead(0xff); },
    };
    // Watchdog, used by the bootloaders to start the program
    this.wdt = 0;
    cpu.onWatchdogReset = () => { this.wdtStart = cpu.cycles; };
    this.wdtStart = 0;
  }
  spm() {
    const {cpu} = this, z = cpu.data[30] | cpu.data[31] << 8 | (this.mega ? (cpu.data[0x5b] & 3) << 16 : 0), op = cpu.data[0x57] & 0x3f, base = z & ~(this.page - 1);
    if (op === 1) { this.buffer[z & this.page - 1 & ~1] = cpu.data[0]; this.buffer[z & this.page - 1 | 1] = cpu.data[1]; }
    else if (op === 3) this.prog.fill(0xff, base, base + this.page);
    else if (op === 5) { for (let i = 0; i < this.page; i++) this.prog[base + i] &= this.buffer[i]; this.buffer.fill(0xff); }
    else if ((op & 0x11) === 0x11) this.buffer.fill(0xff);
    cpu.data[0x57] &= ~0x1f; // done at once
  }
  step() {
    const {cpu} = this, op = cpu.progMem[cpu.pc];
    if (op === 0x95e8) this.spm();
    // LPM of the signature isn't modelled: these bootloaders have it built in.
    A.avrInstruction(cpu);
    cpu.tick();
    if (cpu.SP < this.minSP && cpu.SP > 0x1ff) this.minSP = cpu.SP;
    const w = cpu.data[0x60];
    if (w & 8 && cpu.cycles - this.wdtStart > (2048 << (w & 7 | (w & 32) >> 2)) * 125) return this.reset(true);
    // Bytes arrive at line speed whether or not the chip is ready. Like the real
    // one, it holds three that haven't been read, and loses the rest.
    if (this.rx.length && cpu.cycles >= this.nextByte) {
      const b = this.rx.shift(), ok = Math.abs(this.usart.baudRate / this.baud - 1) < 0.05;
      this.nextByte = cpu.cycles + 160e6 / this.baud;
      if (this.usart.rxEnable && this.fifo.length + (cpu.data[0xc0] >> 7) < 3) this.fifo.push(ok ? b : 0xff & ~b);
    }
    if (this.fifo.length && !(cpu.data[0xc0] & 0x80)) this.usart.writeByte(this.fifo.shift(), true);
  }
  run(ms) { const end = ms * 16000; const start = this.cpu.cycles; let c = this.cpu; while (c === this.cpu ? c.cycles - start < end : false) this.step(); }
  pin(n) { // Uno/Nano numbering: is it an output, and is it high?
    const [p, b] = n < 8 ? ['D', n] : n < 14 ? ['B', n - 8] : ['C', n - 14];
    return ['LOW', 'HIGH', 'input', 'input'][this.ports[p].pinState(b)];
  }
}

// Simulated time: the page's waits last exactly as long as the board thinks they do.
let now = 0, timers = [];
Date.now = () => now;
globalThis.setTimeout = (f, ms = 0) => { timers.push({at: now + ms, f}); };

// Looks like a Web Serial port. The board and the clock run until on = false.
export class FakePort {
  constructor(board) {
    this.board = board; this.dtr = false; this.opens = []; this.on = true;
    const loop = () => {
      if (!this.on) return;
      if (board.asleep > 0) { board.asleep--; board.rx = []; } else board.run(1);
      now++;
      if (this.out?.length) { try { this.ctl.enqueue(new Uint8Array(this.out)); } catch {} this.out = []; }
      const due = timers.filter(t => t.at <= now);
      timers = timers.filter(t => t.at > now);
      due.forEach(t => t.f());
      setImmediate(loop);
    };
    setImmediate(loop);
  }
  async open({baudRate}) {
    if (this.readable) { const e = Error('already open'); e.name = 'InvalidStateError'; throw e; }
    this.opens.push(baudRate);
    this.board.baud = baudRate;
    this.board.rx = [];
    this.readable = new ReadableStream({start: c => { this.ctl = c; }, cancel: () => {}});
    this.writable = new WritableStream({write: chunk => { this.board.rx.push(...chunk); }});
    this.out = [];
    this.board.onByte = b => this.out.push(b);
    if (!this.dtr) { this.dtr = true; this.board.reset(); }
  }
  async setSignals({dataTerminalReady: d}) { if (d && !this.dtr) this.board.reset(); this.dtr = d; }
  async close() { this.readable = this.writable = null; this.dtr = false; this.board.onByte = () => {}; }
}
