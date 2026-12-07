#pragma once

#include <stdint.h>

struct TouchPoint {
    int16_t x;
    int16_t y;
    bool    pressed;
};

#ifdef ARDUINO
#include <Arduino_GFX_Library.h>

class DisplayDriver {
public:
    DisplayDriver();
    bool init();

    Arduino_GFX* gfx() { return canvas_; }
    void flush();
    void flushBand(int16_t y, int16_t h);

    // Backlight control (1 kHz PWM on GPIO 38)
    void setBrightnessPct(uint8_t pct);
    uint8_t brightnessPct() const { return activeBrightnessPct_; }
    void setDimmed(bool dim);
    bool isDimmed() const { return dimmed_; }
    uint8_t cycleBrightness();

    // Polled capacitive touch (GT911 over I2C, returns true once per debounced tap)
    bool pollTap(int16_t& outX, int16_t& outY, uint32_t nowMs);
    uint32_t lastTouchMs() const { return lastTouchMs_; }

private:
    Arduino_DataBus*        bus_;
    Arduino_ESP32RGBPanel*  rgbpanel_;
    Arduino_RGB_Display*    display_;
    Arduino_Canvas*         canvas_;

    uint8_t  gt911Addr_;
    bool     gt911Ready_;
    bool     wasDown_;
    uint32_t lastTapMs_;
    uint32_t lastTouchMs_;

    uint8_t  activeBrightnessPct_;
    uint8_t  dimBrightnessPct_;
    bool     dimmed_;

    void initBacklight();
    void applyPwm(uint8_t pct);
    bool initTouch();
    bool gt911Probe(uint8_t addr);
    void gt911WriteReg(uint16_t reg, uint8_t val);
    uint8_t gt911ReadReg(uint16_t reg);
    bool gt911ReadPoint(uint16_t& x, uint16_t& y);
};
#endif
