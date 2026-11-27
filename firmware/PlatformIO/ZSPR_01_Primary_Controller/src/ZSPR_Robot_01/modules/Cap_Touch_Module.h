#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <AT42QT1070.h>
#include "Universal_Module.h"
#include "hardware_config.h"
#include "board_io.h"

// Command IDs for Cap_Touch_Module::command.
enum class CapTouchCmd : uint8_t
{
    Calibrate, // force recalibration of all keys
    Reset,     // software reset of the chip
};

// AT42QT1070 7-key capacitive touch controller on the shared I2C bus.
//
// The CHANGE and RESET lines sit on the IO expander, which the AT42QT library
// can't drive (it uses native pinMode/digitalWrite). They are therefore not
// handed to the library: setup() configures them through board_io and the
// module polls the status register instead of waiting on CHANGE.
class Cap_Touch_Module : public Universal_Module
{
public:
    static constexpr uint8_t KEY_COUNT = AT42QT1070::KEY_COUNT;

    Cap_Touch_Module(bool enable = true) : Universal_Module(enable)
    {
        _buses = BUS_MASK_I2C; // AT42QT library uses Wire, unlocked
    }

    return_codes_t setup() override
    {
        return_codes_t code = ERROR;
        if (_enabled)
        {
            board_pinMode(BOARD_SENSE_CHG, INPUT); // open-drain, active-low from the chip
            board_pinMode(BOARD_SENSE_RST, OUTPUT);
            board_digitalWrite(BOARD_SENSE_RST, HIGH); // released

            // setup(), not begin(): begin() would re-run Wire.begin() with
            // default pins and undo the HAL's SDA/SCL assignment.
            _chip.setup(Wire);

            _initialized = _chip.communicating();
            if (_initialized)
            {
                read_status();
                code = SUCCESS;
            }
        }
        return code;
    }

    return_codes_t update() override
    {
        if (!_enabled || !_initialized)
            return ERROR;

        uint32_t now = millis();
        if (now - _lastPollMs >= POLL_INTERVAL_MS)
        {
            _lastPollMs = now;
            read_status();
        }
        return SUCCESS;
    }

    /*************************/
    /* CAP TOUCH ACCESSORS   */
    /*************************/
    // Status values are the ones read by the last update(); they take only the
    // module's own lock. The per-key chip settings and live measurements read or
    // write the chip, so they take the I2C bus; they return 0 / false until the
    // chip is communicating (check initialized()) or for a key >= KEY_COUNT.
    uint8_t get_touched_mask(void) const { DataLock l(*this); return _keys; }
    bool any_touched(void) const { DataLock l(*this); return _keys != 0; }
    bool is_key_touched(uint8_t key) const { DataLock l(*this); return key < KEY_COUNT && (_keys & (1u << key)); }
    bool is_calibrating(void) const { DataLock l(*this); return _calibrating; }
    bool is_overflow(void) const { DataLock l(*this); return _overflow; }

    // Live measurement and reference of one key.
    uint16_t get_key_signal(uint8_t key) { return readKey(key, [this](uint8_t k) { return (uint16_t)_chip.getKeySignal(k); }); }
    uint16_t get_key_reference(uint8_t key) { return readKey(key, [this](uint8_t k) { return (uint16_t)_chip.getKeyReference(k); }); }

    // Per-key settings.
    uint8_t get_key_threshold(uint8_t key) { return (uint8_t)readKey(key, [this](uint8_t k) { return (uint16_t)_chip.getKeyDetectThreshold(k); }); }
    uint8_t get_key_aks_level(uint8_t key) { return (uint8_t)readKey(key, [this](uint8_t k) { return (uint16_t)_chip.getKeyAKSLevel(k); }); }
    uint8_t get_key_integrator(uint8_t key) { return (uint8_t)readKey(key, [this](uint8_t k) { return (uint16_t)_chip.getKeyDetectIntegrator(k); }); }

    bool set_key_threshold(uint8_t key, uint8_t value)
    {
        IoLock l(*this);
        if (!_initialized || key >= KEY_COUNT)
            return false;
        _chip.setKeyDetectThreshold(key, value);
        return true;
    }

    bool set_key_aks_level(uint8_t key, uint8_t value)
    {
        IoLock l(*this);
        if (!_initialized || key >= KEY_COUNT)
            return false;
        _chip.setKeyAKSLevel(key, value);
        return true;
    }

    bool set_key_integrator(uint8_t key, uint8_t value)
    {
        IoLock l(*this);
        if (!_initialized || key >= KEY_COUNT)
            return false;
        _chip.setKeyDetectIntegrator(key, value);
        return true;
    }

    // Low-power measurement interval.
    bool set_measurement_interval(uint8_t value)
    {
        IoLock l(*this);
        if (!_initialized)
            return false;
        _chip.setMeasurementIntervalCount(value);
        return true;
    }

    // Max-on duration before the chip auto-recalibrates a stuck key.
    bool set_max_on_duration(uint8_t value)
    {
        IoLock l(*this);
        if (!_initialized)
            return false;
        _chip.setMaxOnDuration(value);
        return true;
    }

protected:
    return_codes_t onCommand(uint16_t id, const Value &in, Value &out) override
    {
        (void)in;
        (void)out;
        if (!_initialized)
            return ERROR;

        switch ((CapTouchCmd)(id & 0xFF))
        {
        case CapTouchCmd::Calibrate:
            _chip.triggerCalibration();
            return SUCCESS;
        case CapTouchCmd::Reset:
            _chip.reset();
            return SUCCESS;
        default:
            return NOT_SUPPORTED;
        }
    }

private:
    static constexpr uint32_t POLL_INTERVAL_MS = 10;

    // Runs `read(key)` on the chip with the module and I2C locks held; 0 if the
    // chip isn't up or the key is out of range.
    template <typename Fn>
    uint16_t readKey(uint8_t key, Fn read)
    {
        IoLock l(*this);
        if (!_initialized || key >= KEY_COUNT)
            return 0;
        return read(key);
    }

    AT42QT1070 _chip{Wire, -1, -1};

    uint8_t _keys = 0;
    bool _calibrating = false;
    bool _overflow = false;
    uint32_t _lastPollMs = 0;

    void read_status(void)
    {
        AT42QT1070::Status st = _chip.getStatus();
        _keys = (uint8_t)(st.bytes >> 8) & 0x7F; // keys field: bits 8..14
        _calibrating = (st.bytes & 0x80) != 0;
        _overflow = (st.bytes & 0x40) != 0;
    }
};
