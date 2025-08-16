#include "led_control.h"
#include "config.h"

static void writeLed(bool on) {
	digitalWrite(LED_PIN, on ? HIGH : LOW);
}

void ledInit() {
	pinMode(LED_PIN, OUTPUT);
	writeLed(false);
}

void ledSetColor(uint32_t color) {
	// Simple on/off based on any non-zero color
	writeLed(color != LED_OFF);
}

void ledBlink(uint32_t color, int times) {
	for (int i = 0; i < times; i++) {
		ledSetColor(color);
		delay(150);
		ledSetColor(LED_OFF);
		delay(150);
	}
}

void ledBreath(uint32_t color) {
	// Placeholder: simple blink to indicate breathing
	ledBlink(color, 1);
}
