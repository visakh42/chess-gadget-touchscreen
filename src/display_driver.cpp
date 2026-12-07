#ifdef ARDUINO

#include "display_driver.h"
#include "board_config.h"
#include "config.h"
#include <Wire.h>
#include <esp_arduino_version.h>

static constexpr uint8_t GT911_ADDR_PRIMARY   = 0x5D;
static constexpr uint8_t GT911_ADDR_SECONDARY = 0x14;
static constexpr uint16_t GT911_REG_COMMAND   = 0x8040;
static constexpr uint16_t GT911_REG_PROD_ID   = 0x8140;
static constexpr uint16_t GT911_REG_PT_INFO   = 0x814E;
static constexpr uint16_t GT911_REG_PT_1      = 0x814F;

DisplayDriver::DisplayDriver()
    : bus_(nullptr),
      rgbpanel_(nullptr),
      display_(nullptr),
      canvas_(nullptr),
      gt911Addr_(GT911_ADDR_PRIMARY),
      gt911Ready_(false),
      wasDown_(false),
      lastTapMs_(0),
      lastTouchMs_(0),
      activeBrightnessPct_(DEFAULT_BRIGHTNESS_PCT),
      dimBrightnessPct_(DIM_BRIGHTNESS_PCT),
      dimmed_(false) {}

bool DisplayDriver::init() {
    initBacklight();
    applyPwm(0); // keep panel dark until ST7701 + framebuffer are ready

    bus_ = new Arduino_SWSPI(
        GFX_NOT_DEFINED /* DC */,
        LCD_SPI_CS,
        LCD_SPI_SCK,
        LCD_SPI_MOSI,
        GFX_NOT_DEFINED /* MISO */
    );

    rgbpanel_ = new Arduino_ESP32RGBPanel(
        LCD_DE, LCD_VSYNC, LCD_HSYNC, LCD_PCLK,
        LCD_R0, LCD_R1, LCD_R2, LCD_R3, LCD_R4,
        LCD_G0, LCD_G1, LCD_G2, LCD_G3, LCD_G4, LCD_G5,
        LCD_B0, LCD_B1, LCD_B2, LCD_B3, LCD_B4,
        LCD_HSYNC_POL, LCD_HSYNC_FP, LCD_HSYNC_PW, LCD_HSYNC_BP,
        LCD_VSYNC_POL, LCD_VSYNC_FP, LCD_VSYNC_PW, LCD_VSYNC_BP,
        0 /* pclk_active_neg */,
        GFX_NOT_DEFINED /* prefer_speed */,
        false /* useBigEndian */,
        0 /* de_idle_high */,
        0 /* pclk_idle_high */,
        10 * SCREEN_WIDTH /* bounce_buffer_size_px */
    );

    display_ = new Arduino_RGB_Display(
        SCREEN_WIDTH,
        SCREEN_HEIGHT,
        rgbpanel_,
        0 /* rotation */,
        true /* auto_flush */,
        bus_,
        GFX_NOT_DEFINED /* RST */,
        st7701_type9_init_operations,
        sizeof(st7701_type9_init_operations)
    );

    if (!display_->begin()) {
        Serial.println("[Display] Arduino_RGB_Display begin() failed!");
        return false;
    }

#if PANEL_SEND_INVOFF
    bus_->sendCommand(0x20); // Display Inversion OFF on command page 0
#endif

    canvas_ = new Arduino_Canvas(SCREEN_WIDTH, SCREEN_HEIGHT, display_);
    if (!canvas_->begin(GFX_SKIP_OUTPUT_BEGIN)) {
        Serial.println("[Display] Arduino_Canvas PSRAM alloc failed! Ensure OPI PSRAM is enabled.");
        return false;
    }

    canvas_->fillScreen(0x0841); // dark slate
    flush();

    initTouch();

    lastTouchMs_ = millis();
    setBrightnessPct(activeBrightnessPct_);
    return true;
}

void DisplayDriver::initBacklight() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcAttach(LCD_BL_PIN, LCD_BL_FREQ_HZ, LCD_BL_RES_BIT);
#else
    ledcSetup(LCD_BL_CHANNEL, LCD_BL_FREQ_HZ, LCD_BL_RES_BIT);
    ledcAttachPin(LCD_BL_PIN, LCD_BL_CHANNEL);
#endif
}

void DisplayDriver::applyPwm(uint8_t pct) {
    if (pct > 100) pct = 100;
    uint32_t duty = ((uint32_t)pct * 255U) / 100U;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcWrite(LCD_BL_PIN, duty);
#else
    ledcWrite(LCD_BL_CHANNEL, duty);
#endif
}

void DisplayDriver::setBrightnessPct(uint8_t pct) {
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;
    activeBrightnessPct_ = pct;
    dimmed_ = false;
    applyPwm(activeBrightnessPct_);
}

void DisplayDriver::setDimmed(bool dim) {
    if (dimmed_ == dim) return;
    dimmed_ = dim;
    applyPwm(dimmed_ ? dimBrightnessPct_ : activeBrightnessPct_);
}

uint8_t DisplayDriver::cycleBrightness() {
    if (activeBrightnessPct_ >= 90) {
        setBrightnessPct(25);
    } else if (activeBrightnessPct_ >= 60) {
        setBrightnessPct(95);
    } else {
        setBrightnessPct(60);
    }
    return activeBrightnessPct_;
}

void DisplayDriver::flush() {
    if (canvas_) canvas_->flush();
}

void DisplayDriver::flushBand(int16_t y, int16_t h) {
    if (!canvas_ || !display_) return;
    if (y < 0) { h += y; y = 0; }
    if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
    if (h <= 0) return;
    uint16_t* fb = canvas_->getFramebuffer();
    if (!fb) return;
    display_->draw16bitRGBBitmap(0, y, fb + (int32_t)y * SCREEN_WIDTH, SCREEN_WIDTH, h);
}

bool DisplayDriver::gt911Probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void DisplayDriver::gt911WriteReg(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(gt911Addr_);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    Wire.write(val);
    Wire.endTransmission();
}

uint8_t DisplayDriver::gt911ReadReg(uint16_t reg) {
    Wire.beginTransmission(gt911Addr_);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    if (Wire.endTransmission(false) != 0) return 0;
    if (Wire.requestFrom(gt911Addr_, (uint8_t)1) != 1) return 0;
    return Wire.read();
}

bool DisplayDriver::initTouch() {
    Wire.begin(TOUCH_SDA, TOUCH_SCL, TOUCH_I2C_FREQ);
    delay(20);

    if (gt911Probe(GT911_ADDR_PRIMARY)) {
        gt911Addr_ = GT911_ADDR_PRIMARY;
    } else if (gt911Probe(GT911_ADDR_SECONDARY)) {
        gt911Addr_ = GT911_ADDR_SECONDARY;
    } else {
        Serial.println("[Touch] GT911 not detected on I2C");
        gt911Ready_ = false;
        return false;
    }

    // Software reset GT911 via command register (since RST/INT pins aren't wired)
    gt911WriteReg(GT911_REG_COMMAND, 0x02);
    delay(15);
    gt911WriteReg(GT911_REG_COMMAND, 0x00);
    delay(20);

    // Clear any pending status flag
    gt911WriteReg(GT911_REG_PT_INFO, 0);

    uint8_t pid0 = gt911ReadReg(GT911_REG_PROD_ID);
    Serial.printf("[Touch] GT911 ready at 0x%02X (id0=0x%02X)\n", gt911Addr_, pid0);
    gt911Ready_ = true;
    return true;
}

bool DisplayDriver::gt911ReadPoint(uint16_t& x, uint16_t& y) {
    if (!gt911Ready_) return false;
    uint8_t status = gt911ReadReg(GT911_REG_PT_INFO);
    uint8_t bufferReady = (status >> 7) & 1;
    uint8_t touches = status & 0x0F;

    if (!bufferReady) {
        return false;
    }

    bool valid = false;
    if (touches > 0 && touches <= 5) {
        Wire.beginTransmission(gt911Addr_);
        Wire.write((uint8_t)(GT911_REG_PT_1 >> 8));
        Wire.write((uint8_t)(GT911_REG_PT_1 & 0xFF));
        if (Wire.endTransmission(false) == 0 && Wire.requestFrom(gt911Addr_, (uint8_t)7) == 7) {
            uint8_t d[7];
            for (int i = 0; i < 7; i++) d[i] = Wire.read();
            x = (uint16_t)d[1] | ((uint16_t)d[2] << 8);
            y = (uint16_t)d[3] | ((uint16_t)d[4] << 8);
            valid = true;
        }
    }

    gt911WriteReg(GT911_REG_PT_INFO, 0);
    return valid;
}

bool DisplayDriver::pollTap(int16_t& outX, int16_t& outY, uint32_t nowMs) {
    if (!gt911Ready_) return false;

    uint16_t rx = 0, ry = 0;
    uint8_t status = gt911ReadReg(GT911_REG_PT_INFO);
    uint8_t bufferReady = (status >> 7) & 1;
    uint8_t touches = status & 0x0F;

    if (!bufferReady) {
        return false;
    }

    bool isDown = (touches > 0 && touches <= 5);
    if (isDown) {
        Wire.beginTransmission(gt911Addr_);
        Wire.write((uint8_t)(GT911_REG_PT_1 >> 8));
        Wire.write((uint8_t)(GT911_REG_PT_1 & 0xFF));
        if (Wire.endTransmission(false) == 0 && Wire.requestFrom(gt911Addr_, (uint8_t)7) == 7) {
            uint8_t d[7];
            for (int i = 0; i < 7; i++) d[i] = Wire.read();
            rx = (uint16_t)d[1] | ((uint16_t)d[2] << 8);
            ry = (uint16_t)d[3] | ((uint16_t)d[4] << 8);
        } else {
            isDown = false;
        }
    }
    gt911WriteReg(GT911_REG_PT_INFO, 0);

    if (!isDown) {
        wasDown_ = false;
        return false;
    }

    lastTouchMs_ = nowMs;

    // Trigger once per press with 220ms debounce
    if (wasDown_ || (nowMs - lastTapMs_) < 220) {
        return false;
    }
    wasDown_ = true;
    lastTapMs_ = nowMs;

    // If screen was dimmed, wake it up and consume this tap
    if (dimmed_) {
        setDimmed(false);
        return false;
    }

    int16_t tx = (int16_t)rx;
    int16_t ty = (int16_t)ry;
#if TOUCH_SWAP_XY
    int16_t tmp = tx; tx = ty; ty = tmp;
#endif
#if TOUCH_MIRROR_X
    tx = (SCREEN_WIDTH - 1) - tx;
#endif
#if TOUCH_MIRROR_Y
    ty = (SCREEN_HEIGHT - 1) - ty;
#endif
    if (tx < 0) tx = 0;
    if (tx >= SCREEN_WIDTH) tx = SCREEN_WIDTH - 1;
    if (ty < 0) ty = 0;
    if (ty >= SCREEN_HEIGHT) ty = SCREEN_HEIGHT - 1;

    outX = tx;
    outY = ty;
    return true;
}

#endif // ARDUINO
