#pragma once

#include <Arduino.h>
#include "Universal_Module.h"
#include <vl53l8cx.h>
#include "hardware_config.h"
#include "board_io.h"

#define VL53L8CX_NB_SPAD 64

// Command IDs for TOF_Module::command.
enum class TofCmd : uint16_t
{
    ToggleResolution = 0U,
    ToggleSignalAmbient,
};

class TOF_Module : public Universal_Module
{
public:
    TOF_Module(bool enable) : Universal_Module(enable)
    {
        sensor_vl53l8cx_top = new VL53L8CX(&SPI, BOARD_VLx_NCS);
        _buses = BUS_MASK_SPI; // chip select goes through the expander, which locks I2C itself
    }

    return_codes_t setup() override
    {
        return_codes_t code = ERROR;
        if (_enabled)
        {
            board_digitalWrite(BOARD_VLx_SPI_N, HIGH);
            board_digitalWrite(BOARD_VLx_LPN, HIGH);

            // Configure VL53L8CX component.
            sensor_vl53l8cx_top->begin();
            _status = sensor_vl53l8cx_top->init();

            if (_status == VL53L8CX_STATUS_OK)
            {
                // Start Measurements
                _status = sensor_vl53l8cx_top->start_ranging();
                _initialized = (_status == VL53L8CX_STATUS_OK);
            }

            uint8_t isDataReady = 0;
            _status = sensor_vl53l8cx_top->check_data_ready(&isDataReady);

            if (_status == VL53L8CX_STATUS_OK)
                code = SUCCESS;
            else if (_status == VL53L8CX_STATUS_TIMEOUT_ERROR)
                code = TIMEOUT;  
                
           NewDataReady = isDataReady;
        }
        return code;
    }

    return_codes_t update() override
    {
        return_codes_t code = ERROR;
        if (_enabled)
        {
            if (!_initialized)
                return code;

            uint8_t isDataReady = 0;

            // do
            // {
            //     _status = sensor_vl53l8cx_top->check_data_ready(&NewDataReady);
            // } while (!NewDataReady);
            _status = sensor_vl53l8cx_top->check_data_ready(&isDataReady);
            if (!isDataReady)
                return TIMEOUT;

            if ((!_status) && (isDataReady != 0))
            {
                _status = sensor_vl53l8cx_top->get_ranging_data(&_resultData);
            }

            if (_status == VL53L8CX_STATUS_OK)
                code = SUCCESS;
            else if (_status == VL53L8CX_STATUS_TIMEOUT_ERROR)
                code = TIMEOUT;

            NewDataReady = isDataReady;
        }

        return code;
    }

    /****************/
    /* TOF COMMANDS */
    /****************/
    uint8_t is_data_ready(void) const
    {
        DataLock l(*this);
        return NewDataReady;
    }

    // The latest ranging frame, distance_mm[] holds resolution *
    // VL53L8CX_NB_TARGET_PER_ZONE entries. The reference points into this module's
    // own buffer: hold a DataLock while you read it so update() can't overwrite it.
    const VL53L8CX_ResultsData &get_results(void) const
    {
        return _resultData;
    }

    // 16 (4x4) or 64 (8x8) zones.
    uint8_t get_resolution(void) const
    {
        DataLock l(*this);
        return _res;
    }

    // Only 16 (4x4) and 64 (8x8) are valid. False for anything else.
    bool set_resolution(uint8_t res)
    {
        if (res != VL53L8CX_RESOLUTION_4X4 && res != VL53L8CX_RESOLUTION_8X8)
            return false;
        IoLock l(*this);
        if (res != _res)
            toggle_resolution(); // only two resolutions, so a change is a toggle
        return true;
    }

    void toggle_resolution(void)
    {
        IoLock l(*this);
        _status = sensor_vl53l8cx_top->stop_ranging();

        switch (_res)
        {
        case VL53L8CX_RESOLUTION_4X4:
            _res = VL53L8CX_RESOLUTION_8X8;
            break;

        case VL53L8CX_RESOLUTION_8X8:
            _res = VL53L8CX_RESOLUTION_4X4;
            break;

        default:
            break;
        }
        _status = sensor_vl53l8cx_top->set_resolution(_res);
        _status = sensor_vl53l8cx_top->start_ranging();
    }

    // True when both signal and ambient reporting are on.
    bool is_signal_and_ambient_enabled(void) const
    {
        DataLock l(*this);
        return _EnableAmbient && _EnableSignal;
    }

    void set_signal_and_ambient(bool on)
    {
        DataLock l(*this);
        _EnableAmbient = on;
        _EnableSignal = on;
    }

    void toggle_signal_and_ambient(void)
    {
        DataLock l(*this);
        _EnableAmbient = (_EnableAmbient) ? false : true;
        _EnableSignal = (_EnableSignal) ? false : true;
    }

protected:
    return_codes_t onCommand(uint16_t id, const Value &in, Value &out) override
    {
        (void)in;
        (void)out;
        switch ((TofCmd)id)
        {
        case TofCmd::ToggleResolution:
            toggle_resolution();
            return SUCCESS;
        case TofCmd::ToggleSignalAmbient:
            toggle_signal_and_ambient();
            return SUCCESS;
        default:
            return NOT_SUPPORTED;
        }
    }

private:
    VL53L8CX *sensor_vl53l8cx_top;

    uint8_t NewDataReady = 0;
    bool _EnableAmbient = false;
    bool _EnableSignal = false;
    uint8_t _res = VL53L8CX_RESOLUTION_4X4;
    uint8_t _status;
    VL53L8CX_ResultsData _resultData;
};