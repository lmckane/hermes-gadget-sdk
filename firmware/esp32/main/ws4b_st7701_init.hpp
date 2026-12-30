// Waveshare ESP32-S3-Touch-LCD-4B ST7701 init values, adapted from
// waveshareteam/Waveshare-ESP32-components at fd97775dc0454748f80cc2af7117c480c464b31f
// bsp/esp32_s3_touch_lcd_4b/esp32_s3_touch_lcd_4b.c (Apache-2.0).
// See THIRD_PARTY_NOTICES.md and LICENSES/Waveshare-ESP32-components-4B.txt.
#pragma once
#include "esp_lcd_st7701.h"
namespace hgp {
namespace {
static const uint8_t kWs4bInitData1[] = {0x77, 0x01, 0x00, 0x00, 0x10};
static const uint8_t kWs4bInitData2[] = {0x3B, 0x00};
static const uint8_t kWs4bInitData3[] = {0x0D, 0x02};
static const uint8_t kWs4bInitData4[] = {0x21, 0x08};
static const uint8_t kWs4bInitData5[] = {0x08};
static const uint8_t kWs4bInitData6[] = {0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18};
static const uint8_t kWs4bInitData7[] = {0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18};
static const uint8_t kWs4bInitData8[] = {0x77, 0x01, 0x00, 0x00, 0x11};
static const uint8_t kWs4bInitData9[] = {0x60};
static const uint8_t kWs4bInitData10[] = {0x30};
static const uint8_t kWs4bInitData11[] = {0x87};
static const uint8_t kWs4bInitData12[] = {0x80};
static const uint8_t kWs4bInitData13[] = {0x49};
static const uint8_t kWs4bInitData14[] = {0x85};
static const uint8_t kWs4bInitData15[] = {0x21};
static const uint8_t kWs4bInitData16[] = {0x78};
static const uint8_t kWs4bInitData17[] = {0x78};
static const uint8_t kWs4bInitData18[] = {0x00, 0x1B, 0x02};
static const uint8_t kWs4bInitData19[] = {0x08, 0xA0, 0x00, 0x00, 0x07, 0xA0, 0x00, 0x00, 0x00, 0x44, 0x44};
static const uint8_t kWs4bInitData20[] = {0x11, 0x11, 0x44, 0x44, 0xED, 0xA0, 0x00, 0x00, 0xEC, 0xA0, 0x00, 0x00};
static const uint8_t kWs4bInitData21[] = {0x00, 0x00, 0x11, 0x11};
static const uint8_t kWs4bInitData22[] = {0x44, 0x44};
static const uint8_t kWs4bInitData23[] = {0x0A, 0xE9, 0xD8, 0xA0, 0x0C, 0xEB, 0xD8, 0xA0, 0x0E, 0xED, 0xD8, 0xA0, 0x10, 0xEF, 0xD8, 0xA0};
static const uint8_t kWs4bInitData24[] = {0x00, 0x00, 0x11, 0x11};
static const uint8_t kWs4bInitData25[] = {0x44, 0x44};
static const uint8_t kWs4bInitData26[] = {0x09, 0xE8, 0xD8, 0xA0, 0x0B, 0xEA, 0xD8, 0xA0, 0x0D, 0xEC, 0xD8, 0xA0, 0x0F, 0xEE, 0xD8, 0xA0};
static const uint8_t kWs4bInitData27[] = {0x02, 0x00, 0xE4, 0xE4, 0x88, 0x00, 0x40};
static const uint8_t kWs4bInitData28[] = {0x3C, 0x00};
static const uint8_t kWs4bInitData29[] = {0xAB, 0x89, 0x76, 0x54, 0x02, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x20, 0x45, 0x67, 0x98, 0xBA};
static const uint8_t kWs4bInitData30[] = {0x77, 0x01, 0x00, 0x00, 0x00};
static const uint8_t kWs4bInitData31[] = {0x00};
static const uint8_t kWs4bInitData32[] = {0x66};
static const st7701_lcd_init_cmd_t kWs4bInitCommands[] = {
    {0x11, nullptr, 0, 120},
    {0xFF, kWs4bInitData1, 5, 0},
    {0xC0, kWs4bInitData2, 2, 0},
    {0xC1, kWs4bInitData3, 2, 0},
    {0xC2, kWs4bInitData4, 2, 0},
    {0xCD, kWs4bInitData5, 1, 0},
    {0xB0, kWs4bInitData6, 16, 0},
    {0xB1, kWs4bInitData7, 16, 0},
    {0xFF, kWs4bInitData8, 5, 0},
    {0xB0, kWs4bInitData9, 1, 0},
    {0xB1, kWs4bInitData10, 1, 0},
    {0xB2, kWs4bInitData11, 1, 0},
    {0xB3, kWs4bInitData12, 1, 0},
    {0xB5, kWs4bInitData13, 1, 0},
    {0xB7, kWs4bInitData14, 1, 0},
    {0xB8, kWs4bInitData15, 1, 0},
    {0xC1, kWs4bInitData16, 1, 0},
    {0xC2, kWs4bInitData17, 1, 20},
    {0xE0, kWs4bInitData18, 3, 0},
    {0xE1, kWs4bInitData19, 11, 0},
    {0xE2, kWs4bInitData20, 12, 0},
    {0xE3, kWs4bInitData21, 4, 0},
    {0xE4, kWs4bInitData22, 2, 0},
    {0xE5, kWs4bInitData23, 16, 0},
    {0xE6, kWs4bInitData24, 4, 0},
    {0xE7, kWs4bInitData25, 2, 0},
    {0xE8, kWs4bInitData26, 16, 0},
    {0xEB, kWs4bInitData27, 7, 0},
    {0xEC, kWs4bInitData28, 2, 0},
    {0xED, kWs4bInitData29, 16, 0},
    {0xFF, kWs4bInitData30, 5, 0},
    {0x36, kWs4bInitData31, 1, 0},
    {0x3A, kWs4bInitData32, 1, 0},
    {0x21, nullptr, 0, 120},
    {0x29, nullptr, 0, 0},
};
}  // namespace
}  // namespace hgp
