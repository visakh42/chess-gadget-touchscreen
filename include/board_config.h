#pragma once

// Hardware pinout and timing configuration for AITRIP / Guition ESP32-S3-4848S040
// Display: 4.0" 480x480 RGB565 IPS TFT (ST7701S)
// Touch:   Goodix GT911 Capacitive (I2C 0x5D)
// MCU:     ESP32-S3-WROOM-1 N16R8 (16MB QIO Flash, 8MB OPI PSRAM)

#define SCREEN_WIDTH   480
#define SCREEN_HEIGHT  480

// 3-wire SPI initialization bus for ST7701S
#define LCD_SPI_CS     39
#define LCD_SPI_SCK    48
#define LCD_SPI_MOSI   47

// RGB565 parallel DPI bus
#define LCD_DE         18
#define LCD_VSYNC      17
#define LCD_HSYNC      16
#define LCD_PCLK       21

// RGB565 data pins (R0..R4, G0..G5, B0..B4)
#define LCD_R0         11
#define LCD_R1         12
#define LCD_R2         13
#define LCD_R3         14
#define LCD_R4         0

#define LCD_G0         8
#define LCD_G1         20
#define LCD_G2         3
#define LCD_G3         46
#define LCD_G4         9
#define LCD_G5         10

#define LCD_B0         4
#define LCD_B1         5
#define LCD_B2         6
#define LCD_B3         7
#define LCD_B4         15

// RGB panel timings
#define LCD_HSYNC_POL  1
#define LCD_HSYNC_FP   10
#define LCD_HSYNC_PW   8
#define LCD_HSYNC_BP   50

#define LCD_VSYNC_POL  1
#define LCD_VSYNC_FP   10
#define LCD_VSYNC_PW   8
#define LCD_VSYNC_BP   20

// Some 2025/2026 board revisions invert colors after st7701_type9_init_operations.
// Set to 0 if colors appear inverted on your unit.
#define PANEL_SEND_INVOFF 1

// Backlight PWM (CRITICAL: must be 1000 Hz; 20 kHz fails to start on this board)
#define LCD_BL_PIN     38
#define LCD_BL_FREQ_HZ 1000
#define LCD_BL_RES_BIT 8
#define LCD_BL_CHANNEL 0

// GT911 capacitive touch (polled; INT/RST are not wired on ESP32-4848S040)
#define TOUCH_SDA      19
#define TOUCH_SCL      45
#define TOUCH_INT      -1
#define TOUCH_RST      -1
#define TOUCH_I2C_FREQ 400000
#define TOUCH_ROTATION 0   // Adjust (0/1/2/3) or flip flags if mounted rotated
#define TOUCH_SWAP_XY  0
#define TOUCH_MIRROR_X 0
#define TOUCH_MIRROR_Y 0
