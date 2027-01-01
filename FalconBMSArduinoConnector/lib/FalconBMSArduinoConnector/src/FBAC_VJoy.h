#ifndef FBAC_VJOY_H
#define FBAC_VJOY_H

// Buttons, switches and pots on a board that can't be a USB joystick itself
// (Uno, Nano, Mega, ESP32, ...).
//
//   board --USB serial-- FBAC PC app -- vJoy (virtual joystick) -- Falcon BMS
//
// Needs vJoy on the PC, and a vJoy device picked for this board in the FBAC app.
// Works the same on an I2C slave (see FBAC_I2C.h).
//
// The complete state is sent on every change and every half second, so nothing
// gets stuck when a message is lost. If this board goes quiet the PC releases
// its buttons; axes stay where they were.

#include <Arduino.h>
#include "FalconBMSArduinoConnector.h"

// How many buttons pressButton() can work on at the same moment
#ifndef FBAC_VJOY_PRESSES
#define FBAC_VJOY_PRESSES 8
#endif

// What analogRead() returns at most
#ifndef FBAC_ANALOG_MAX
#if defined(ESP32)
#define FBAC_ANALOG_MAX 4095
#else
#define FBAC_ANALOG_MAX 1023
#endif
#endif

enum FbacAxis : uint8_t
{
  FBAC_AXIS_X = 0,
  FBAC_AXIS_Y = 1,
  FBAC_AXIS_Z = 2,
  FBAC_AXIS_RX = 3,
  FBAC_AXIS_RY = 4,
  FBAC_AXIS_RZ = 5,
  FBAC_AXIS_SLIDER1 = 6,
  FBAC_AXIS_SLIDER2 = 7
};

class FBAC_VJoy
{
public:
  explicit FBAC_VJoy(FalconBMSArduinoConnector &bms)
      : _bms(bms), _buttonBytes(0), _axisMask(0), _status(INPUTS_OFF), _buttonsChanged(false), _axesChanged(false), _lastSend(0)
  {
    memset(_buttons, 0, sizeof(_buttons));
    memset(_axes, 0, sizeof(_axes));
    memset(_presses, 0, sizeof(_presses));
  }

  // Button 1 to 128. Call it as often as you like with the current state.
  void setButton(uint8_t button, bool pressed)
  {
    if (button < 1 || button > FBAC_MAX_BUTTONS)
      return;
    uint8_t i = (button - 1) / 8, bit = 1 << ((button - 1) % 8);
    if (i >= _buttonBytes)
    {
      _buttonBytes = i + 1;
      _buttonsChanged = true;
    }
    if (((_buttons[i] & bit) != 0) == pressed)
      return;
    _buttons[i] ^= bit;
    _buttonsChanged = true;
  }

  // One short press, for example for each click of a rotary encoder. Fast
  // clicks are counted and played one after the other. Don't use setButton()
  // on the same button.
  void pressButton(uint8_t button)
  {
    if (button < 1 || button > FBAC_MAX_BUTTONS || !_bms.supportsInputs())
      return;
    Press *slot = nullptr;
    for (uint8_t i = 0; i < FBAC_VJOY_PRESSES; i++)
    {
      if (_presses[i].button == button)
      {
        slot = &_presses[i];
        break;
      }
      if (!slot && _presses[i].button == 0)
        slot = &_presses[i];
    }
    if (!slot)
      return;
    slot->button = button;
    if (slot->waiting < maxWaiting)
      slot->waiting++;
  }

  // Position of an axis, from 0 to max: vjoy.setAxis(FBAC_AXIS_X, analogRead(A0));
  void setAxis(FbacAxis axis, long value, long max = FBAC_ANALOG_MAX)
  {
    if (axis >= FBAC_MAX_AXES || max <= 0)
      return;
    if (value < 0)
      value = 0;
    if (value > max)
      value = max;
    while (max > 65535) // keeps the multiplication below within 32 bits
    {
      max /= 2;
      value /= 2;
    }
    if (value > max)
      value = max;
    uint16_t position = (uint32_t)value * axisMax / max;
    uint16_t old = _axes[axis];
    bool isNew = !(_axisMask & (1 << axis));
    uint16_t moved = position > old ? position - old : old - position;
    // Ignore the noise of a resting pot, but always reach both ends
    if (!isNew && (moved == 0 || (moved < axisNoise && position != 0 && position != axisMax)))
      return;
    _axisMask |= 1 << axis;
    _axes[axis] = position;
    _axesChanged = true;
  }

  // Call in loop(), after bms.update()
  void update()
  {
    if (!_bms.supportsInputs())
    {
      _status = INPUTS_OFF;
      _buttonsChanged = true; // tell the PC everything once it is back
      for (uint8_t i = 0; i < FBAC_VJOY_PRESSES; i++)
        cancel(_presses[i]);
      return;
    }
    for (uint8_t i = 0; i < FBAC_VJOY_PRESSES; i++)
      play(_presses[i]);

    // The pause after a button message also hides the bouncing of its contact
    unsigned long quiet = millis() - _lastSend;
    if ((_buttonsChanged && quiet >= buttonMs) || (_axesChanged && quiet >= axisMs) || quiet >= refreshMs)
      send();
  }

  // True while the PC app feeds a vJoy device with this board's inputs
  bool isReady() { return _status == INPUTS_OK; }

  // Why not: INPUTS_OFF, INPUTS_NO_VJOY or INPUTS_NO_DEVICE (see FBAC_Commands.h)
  FbacInputStatus status() { return _status; }

private:
  enum Phase : uint8_t
  {
    IDLE,
    PRESSING,  // on its way to the PC
    PRESSED,   // the PC has it
    RELEASING,
    RELEASED
  };
  struct Press
  {
    uint8_t button; // 0 = free
    uint8_t waiting;
    Phase phase;
    uint16_t since;
  };
  static const uint8_t maxWaiting = 50;
  static const uint16_t axisMax = 32767;
  static const uint16_t axisNoise = 100; // 0.3 %
  static const uint8_t buttonMs = 10;
  static const uint8_t axisMs = 20;
  static const uint16_t refreshMs = 500;
  static const uint8_t pressMs = 50;   // long enough for the sim to notice
  static const uint8_t releaseMs = 30; // gap between two presses

  FalconBMSArduinoConnector &_bms;
  uint8_t _buttons[FBAC_MAX_BUTTONS / 8];
  uint16_t _axes[FBAC_MAX_AXES];
  Press _presses[FBAC_VJOY_PRESSES];
  uint8_t _buttonBytes; // bytes of _buttons in use
  uint8_t _axisMask;    // axes in use
  FbacInputStatus _status;
  bool _buttonsChanged;
  bool _axesChanged;
  unsigned long _lastSend;

  void cancel(Press &p)
  {
    if (p.phase == PRESSING || p.phase == PRESSED)
      setButton(p.button, false);
    p.button = 0;
    p.waiting = 0;
    p.phase = IDLE;
  }

  void play(Press &p)
  {
    if (p.button == 0)
      return;
    uint16_t passed = (uint16_t)millis() - p.since;
    if (p.phase == IDLE || (p.phase == RELEASED && passed >= releaseMs))
    {
      if (p.waiting == 0)
      {
        p.button = 0;
        p.phase = IDLE;
        return;
      }
      p.waiting--;
      setButton(p.button, true);
      p.phase = PRESSING;
    }
    else if (p.phase == PRESSED && passed >= pressMs)
    {
      setButton(p.button, false);
      p.phase = RELEASING;
    }
  }

  void send()
  {
    uint8_t payload[FBAC_INPUTS_MAX_PAYLOAD];
    uint8_t n = 0;
    payload[n++] = 0; // source: this board
    payload[n++] = _buttonBytes;
    payload[n++] = _axisMask;
    for (uint8_t i = 0; i < _buttonBytes; i++)
      payload[n++] = _buttons[i];
    for (uint8_t i = 0; i < FBAC_MAX_AXES; i++)
    {
      if (!(_axisMask & (1 << i)))
        continue;
      payload[n++] = _axes[i] & 0xFF;
      payload[n++] = _axes[i] >> 8;
    }

    uint8_t length;
    const uint8_t *reply = _bms.relayInputs(payload, n, length);
    _lastSend = millis();
    if (!reply || length < 4 || reply[2] == INPUTS_DAMAGED)
    {
      _buttonsChanged = true; // try again
      return;
    }
    _status = (FbacInputStatus)reply[2];
    _buttonsChanged = false;
    _axesChanged = false;
    for (uint8_t i = 0; i < FBAC_VJOY_PRESSES; i++)
    {
      Press &p = _presses[i];
      if (p.phase != PRESSING && p.phase != RELEASING)
        continue;
      p.phase = p.phase == PRESSING ? PRESSED : RELEASED;
      p.since = (uint16_t)millis();
    }
  }
};

#endif
