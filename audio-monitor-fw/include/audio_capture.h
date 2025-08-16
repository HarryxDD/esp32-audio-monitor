#ifndef AUDIO_CAPTURE_H
#define AUDIO_CAPTURE_H

#include <Arduino.h>

bool audioCaptureInit();
void audioCaptureTask(void *pvParameters);
void audioCaptureDeinit();

extern volatile float g_latestRms;

// Recording control APIs
bool audioStartRecording(uint32_t durationMs);
bool audioStopRecording();
bool audioIsRecording();
bool audioHasRecording();
size_t audioGetRecordedSamples();
const int16_t* audioGetRecordedBuffer();
uint32_t audioGetRecordCapacityMs();

#endif
