#ifndef WAVE_WORD_H
#define WAVE_WORD_H

#include <Arduino.h>

bool wakeWordInit();
void wakeWordDetectionTask(void *pvParameters);

#endif 