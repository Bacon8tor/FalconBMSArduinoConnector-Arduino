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
// A slave's buttons and axes (FBAC_VJoy.h) travel the other way. When a poll shows
// CMD_INPUTS, the master fetches the frame in pieces before it answers:
//   select: master writes [seq][0xFE][offset][check]
//   piece : master reads  [seq][offset][28 bytes, padded with 0][check]
//
// seq changes with every request, so a late reply can't answer the wrong one.
// A damaged transfer is dropped, and the next poll starts that reply again.

#include <Arduino.h>
#include <Wire.h>
#include "FalconBMSArduinoConnector.h"

#define FBAC_I2C_MAGIC 0xF8
#define FBAC_I2C_CHUNK 28 // + 3 = 31, fits the 32 byte Wire buffer of an Uno
#define FBAC_I2C_SELECT 0xFE // in place of an offset, which never gets this high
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
    const uint8_t *packet;
    if (cmd == CMD_INPUTS)
    {
      uint8_t frame[FBAC_INPUTS_MAX_PAYLOAD + 3]; // [cmd][len][payload][sum]
      if (!fetchInputs(s.address, poll[1], frame))
        return; // the slave keeps asking
      frame[2] = s.address; // so the PC can tell the boards apart
      packet = _bms.relayInputs(&frame[2], frame[1], length);
    }
    else
    {
      packet = _bms.relayRequest(cmd, length);
    }
    if (packet)
      send(s.address, poll[1], packet, length);
  }

  bool fetchInputs(uint8_t address, uint8_t seq, uint8_t *frame)
  {
    uint8_t length = 2; // the real length is in the first piece
    for (uint8_t offset = 0; offset < length; offset += FBAC_I2C_CHUNK)
    {
      _wire->beginTransmission(address);
      _wire->write(seq);
      _wire->write((uint8_t)FBAC_I2C_SELECT);
      _wire->write(offset);
      _wire->write((uint8_t)(0xFF - (uint8_t)(seq + FBAC_I2C_SELECT + offset)));
      if (_wire->endTransmission() != 0)
        return false;

      const uint8_t size = FBAC_I2C_CHUNK + 3;
      uint8_t piece[size];
      uint8_t sum = 0;
      uint8_t got = _wire->requestFrom(address, size);
      for (uint8_t i = 0; _wire->available(); i++)
      {
        uint8_t b = _wire->read();
        if (i >= size)
          continue;
        piece[i] = b;
        sum += b;
      }
      if (got != size || sum != 0xFF || piece[0] != seq || piece[1] != offset)
        return false;
      if (offset == 0)
      {
        if (piece[2] != CMD_INPUTS || piece[3] < 3 || piece[3] > FBAC_INPUTS_MAX_PAYLOAD)
          return false;
        length = piece[3] + 3;
      }
      for (uint8_t i = 0; i < FBAC_I2C_CHUNK && offset + i < length; i++)
        frame[offset + i] = piece[2 + i];
    }
    uint8_t sum = 0;
    for (uint8_t i = 0; i < length - 1; i++)
      sum += frame[i];
    return sum == frame[length - 1];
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
      : _wire(nullptr), _address(address), _cmd(CMD_UNKNOWN), _seq(0), _length(0), _ready(false), _polled(false), _outLength(0), _selected(false), _selectedOffset(0), _pos(0), _seen(false), _lastSeen(0) {}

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
    startRequest();
    _cmd = cmd;
    return 1;
  }
  // A request that carries data: [CMD_INPUTS][len][payload][sum]
  size_t write(const uint8_t *frame, size_t size) override
  {
    if (size == 1)
      return write(frame[0]);
    if (size < 3 || size > sizeof(_out) || frame[0] != CMD_INPUTS)
      return 0;
    startRequest();
    for (uint8_t i = 0; i < size; i++)
      _out[i] = frame[i];
    _outLength = size;
    _cmd = CMD_INPUTS;
    return size;
  }

private:
  TwoWire *_wire;
  uint8_t _address;
  volatile uint8_t _cmd; // the request waiting for an answer, or CMD_UNKNOWN
  volatile uint8_t _seq;
  volatile uint8_t _length;
  volatile bool _ready;
  volatile bool _polled;
  volatile uint8_t _out[FBAC_INPUTS_MAX_PAYLOAD + 3]; // the request, if it carries data
  volatile uint8_t _outLength;
  volatile bool _selected; // the master's next read is for a piece of _out
  volatile uint8_t _selectedOffset;
  uint8_t _pos;
  bool _seen;
  unsigned long _lastSeen;
  uint8_t _packet[132]; // [0xAA] added here, then [type][len][up to 128][sum]

  void startRequest()
  {
    _cmd = CMD_UNKNOWN; // from here the interrupt leaves the packets alone
    _selected = false;
    _ready = false;
    _length = 0;
    _pos = 0;
    _seq = _seq + 1;
  }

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
    _polled = true;
    if (_selected)
    {
      _selected = false;
      sendPiece(_selectedOffset);
      return;
    }
    uint8_t poll[4] = {FBAC_I2C_MAGIC, _seq, _cmd, 0};
    poll[3] = 0xFF - (uint8_t)(poll[0] + poll[1] + poll[2]);
    _wire->write(poll, sizeof(poll));
  }

  void sendPiece(uint8_t offset)
  {
    uint8_t piece[FBAC_I2C_CHUNK + 3];
    piece[0] = _seq;
    piece[1] = offset;
    uint8_t sum = piece[0] + piece[1];
    for (uint8_t i = 0; i < FBAC_I2C_CHUNK; i++)
    {
      uint8_t b = offset + i < _outLength ? _out[offset + i] : 0;
      piece[2 + i] = b;
      sum += b;
    }
    piece[FBAC_I2C_CHUNK + 2] = 0xFF - sum;
    _wire->write(piece, sizeof(piece));
  }

  void takeChunk(int count)
  {
    if (count < 4 || _cmd == CMD_UNKNOWN)
      return;
    uint8_t seq = _wire->read();
    uint8_t offset = _wire->read();
    uint8_t n = count - 3;
    if (offset == FBAC_I2C_SELECT)
    {
      uint8_t wanted = _wire->read();
      uint8_t check = _wire->read();
      if (n == 1 && seq == _seq && _cmd == CMD_INPUTS && (uint8_t)(seq + offset + wanted + check) == 0xFF)
      {
        _selectedOffset = wanted;
        _selected = true;
      }
      return;
    }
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
