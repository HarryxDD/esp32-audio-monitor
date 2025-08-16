#ifndef LED_CONTROL_H
#define LED_CONTROL_H

#include <Arduino.h>

// LED Colors
#define LED_OFF    0x000000
#define LED_RED    0xFF0000
#define LED_GREEN  0x00FF00
#define LED_BLUE   0x0000FF
#define LED_ORANGE 0xFF8000
#define LED_PURPLE 0xFF00FF

void ledInit();
void ledSetColor(uint32_t color);
void ledBlink(uint32_t color, int times);
void ledBreath(uint32_t color);

#endif
