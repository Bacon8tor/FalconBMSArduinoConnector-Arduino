#ifndef FBAC_I2C_H
#define FBAC_I2C_H

// Several Arduinos on one USB cable.
//
//   PC --USB-- master --I2C-- slave, slave, slave ...
//
// A slave runs the normal FalconBMSArduinoConnector class. Its requests travel
// over I2C instead of USB; the master passes them to the PC and sends the reply
// back. Every get...() call works on a slave, including DED and PFL.
//
// On the wire (the master starts every transfer):
//   poll  : master reads  [0xF8][seq][cmd or 0][check]
//   reply : master writes [seq][offset][up to 28 bytes][check], repeated until
//           the whole PC packet [type][len][data][sum] has been sent
// seq changes with every request, so a late reply can't answer the wrong one.
// A damaged transfer is dropped, and the next poll starts that reply again.

#include <Arduino.h>
#include <Wire.h>
#include "FalconBMSArduinoConnector.h"

#define FBAC_I2C_MAGIC 0xF8
#define FBAC_I2C_CHUNK 28 // + 3 = 31, fits the 32 byte Wire buffer of an Uno
#ifndef FBAC_I2C_MAX_SLAVES
#define FBAC_I2C_MAX_SLAVES 8
#endif

// Runs on the Arduino that is plugged into the PC.
class FBAC_I2C_Master
{
public:
  explicit FBAC_I2C_Master(FalconBMSArduinoConnector &bms) : _bms(bms), _wire(nullptr), _clock(0), _count(0) {}

  // 100 kHz suits cables between panels. 400000 is faster but needs short wires.
  void begin(TwoWire &wire = Wire, uint32_t clock = 100000)
  {
    _wire = &wire;
    _clock = clock;
    _wire->begin();
    setTimeout(*_wire, 0);
  }

  // Address 0x08 to 0x77, different for every device on the bus.
  bool addSlave(uint8_t address)
  {
    if (address < 0x08 || address > 0x77 || find(address) >= 0 || _count >= FBAC_I2C_MAX_SLAVES)
      return false;
    _slaves[_count].address = address;
    _slaves[_count].failures = maxFailures; // offline until it answers
    _slaves[_count].lastPoll = millis() - retryMs;
    _count++;
    return true;
  }

  bool isSlaveOnline(uint8_t address)
  {
    int i = find(address);
    return i >= 0 && _slaves[i].failures < maxFailures;
  }

  // Call in loop(), after bms.update(). Answers at most one request per slave.
  void update()
  {
    if (!_wire || _count == 0)
      return;
    _wire->setClock(_clock); // a screen library on the same bus may have changed it
    for (uint8_t i = 0; i < _count; i++)
      service(_slaves[i]);
  }

private:
  struct Slave
  {
    uint8_t address;
    uint8_t failures;
    unsigned long lastPoll;
  };
  static const uint8_t maxFailures = 3;
  static const unsigned long retryMs = 500; // how often to look for a missing slave

  FalconBMSArduinoConnector &_bms;
  TwoWire *_wire;
  uint32_t _clock;
  uint8_t _count;
  Slave _slaves[FBAC_I2C_MAX_SLAVES];

  // Without a timeout, a slave that loses power mid-transfer hangs the master.
  // Only some Wire versions have (and need) this call.
  template <class W>
  static auto setTimeout(W &w, int) -> decltype(w.setWireTimeout(25000UL, true)) { w.setWireTimeout(25000UL, true); }
  template <class W>
  static void setTimeout(W &, long) {}

  int find(uint8_t address)
  {
    for (uint8_t i = 0; i < _count; i++)
      if (_slaves[i].address == address)
        return i;
    return -1;
  }

  void service(Slave &s)
  {
    if (s.failures >= maxFailures && millis() - s.lastPoll < retryMs)
      return;
    s.lastPoll = millis();

    uint8_t poll[4] = {0, 0, 0, 0};
    uint8_t got = _wire->requestFrom(s.address, (uint8_t)4);
    for (uint8_t i = 0; _wire->available(); i++)
    {
      uint8_t b = _wire->read();
      if (i < 4)
        poll[i] = b;
    }
    if (got != 4 || poll[0] != FBAC_I2C_MAGIC || (uint8_t)(poll[0] + poll[1] + poll[2] + poll[3]) != 0xFF)
    {
      if (s.failures < maxFailures)
        s.failures++;
      return;
    }
    s.failures = 0;

    // While the PC is away slaves get no answer, so they notice it too
    uint8_t cmd = poll[2];
    if (cmd == CMD_UNKNOWN || !_bms.isConnected())
      return;

    if (cmd == CMD_PING)
    {
      const uint8_t pong[] = {CMD_PING, 1, 0xAB, (uint8_t)(CMD_PING + 1 + 0xAB)};
      send(s.address, poll[1], pong, sizeof(pong));
      return;
    }
    uint8_t length;
    const uint8_t *packet = _bms.relayRequest(cmd, length);
    if (packet)
      send(s.address, poll[1], packet, length);
  }

  void send(uint8_t address, uint8_t seq, const uint8_t *packet, uint8_t length)
  {
    for (uint8_t offset = 0; offset < length; offset += FBAC_I2C_CHUNK)
    {
      uint8_t n = length - offset < FBAC_I2C_CHUNK ? length - offset : FBAC_I2C_CHUNK;
      uint8_t sum = seq + offset;
      _wire->beginTransmission(address);
      _wire->write(seq);
      _wire->write(offset);
      for (uint8_t i = 0; i < n; i++)
      {
        _wire->write(packet[offset + i]);
        sum += packet[offset + i];
      }
      _wire->write((uint8_t)(0xFF - sum));
      if (_wire->endTransmission() != 0)
        return; // the slave keeps asking until it has everything
    }
  }
};

// Runs on the other Arduinos. Hand it to bms.begin() in place of Serial.
class FBAC_I2C_Slave : public Stream
{
public:
  explicit FBAC_I2C_Slave(uint8_t address)
      : _wire(nullptr), _address(address), _cmd(CMD_UNKNOWN), _seq(0), _length(0), _ready(false), _polled(false), _pos(0), _seen(false), _lastSeen(0) {}

  void begin(TwoWire &wire = Wire)
  {
    _wire = &wire;
    instance() = this;
    _wire->onReceive(onReceive);
    _wire->onRequest(onRequest);
    _wire->begin(_address);
  }

  // Is the master talking to this board? Works without the PC, so it is the
  // first thing to check when a slave stays dark.
  bool isMasterOnline()
  {
    if (_polled)
    {
      _polled = false;
      _seen = true;
      _lastSeen = millis();
    }
    return _seen && millis() - _lastSeen < 2000;
  }

  // Stream, used by FalconBMSArduinoConnector
  int available() override { return _ready ? _length - _pos : 0; }
  int peek() override { return available() ? _packet[_pos] : -1; }
  int read() override { return available() ? _packet[_pos++] : -1; }
  void flush() {}
  using Print::write;
  size_t write(uint8_t cmd) override
  {
    if (cmd == FBAC_HANDSHAKE_ACK)
      return 1; // only means something on the USB link
    _cmd = CMD_UNKNOWN; // from here the interrupt leaves the packet alone
    _ready = false;
    _length = 0;
    _pos = 0;
    _seq = _seq + 1;
    _cmd = cmd;
    return 1;
  }

private:
  TwoWire *_wire;
  uint8_t _address;
  volatile uint8_t _cmd; // the request waiting for an answer, or CMD_UNKNOWN
  volatile uint8_t _seq;
  volatile uint8_t _length;
  volatile bool _ready;
  volatile bool _polled;
  uint8_t _pos;
  bool _seen;
  unsigned long _lastSeen;
  uint8_t _packet[132]; // [0xAA] added here, then [type][len][up to 128][sum]

  static FBAC_I2C_Slave *&instance()
  {
    static FBAC_I2C_Slave *self = nullptr;
    return self;
  }
  static void onRequest() { instance()->answerPoll(); }
  static void onReceive(int count)
  {
    instance()->takeChunk(count);
    // Bytes left unread make Wire ignore everything that is sent from then on
    while (instance()->_wire->available())
      instance()->_wire->read();
  }

  // These two run in an interrupt
  void answerPoll()
  {
    uint8_t poll[4] = {FBAC_I2C_MAGIC, _seq, _cmd, 0};
    poll[3] = 0xFF - (uint8_t)(poll[0] + poll[1] + poll[2]);
    _wire->write(poll, sizeof(poll));
    _polled = true;
  }

  void takeChunk(int count)
  {
    if (count < 4 || _cmd == CMD_UNKNOWN)
      return;
    uint8_t seq = _wire->read();
    uint8_t offset = _wire->read();
    uint8_t n = count - 3;
    if (seq != _seq || (offset != 0 && offset != _length) || offset + n >= (int)sizeof(_packet))
      return;
    uint8_t sum = seq + offset;
    for (uint8_t i = 0; i < n; i++)
    {
      uint8_t b = _wire->read();
      _packet[1 + offset + i] = b;
      sum += b;
    }
    sum += (uint8_t)_wire->read();
    if (sum != 0xFF)
    {
      _length = 0;
      return;
    }
    _length = offset + n;
    if (_length >= 3 && _length == _packet[2] + 3)
    {
      _packet[0] = FBAC_PACKET_START;
      _length = _length + 1;
      _cmd = CMD_UNKNOWN;
      _ready = true;
    }
  }
};

#endif
