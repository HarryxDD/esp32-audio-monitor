#include <math.h>
#include <string.h>
#include <esp_timer.h>
#include "config.h"
#include "wake_word.h"
#include "network.h"

extern QueueHandle_t audioQueue;
extern QueueHandle_t alertQueue;

bool wakeWordInit() {
	return true;
}

void wakeWordDetectionTask(void *pvParameters) {
	(void)pvParameters;
	int16_t buffer[AUDIO_BUFFER_SIZE];
	int highEnergyCount = 0;
	for (;;) {
		if (xQueueReceive(audioQueue, buffer, pdMS_TO_TICKS(100)) == pdTRUE) {
			float rms = 0.0f;
			for (int i = 0; i < AUDIO_BUFFER_SIZE; i++) {
				rms += buffer[i] * buffer[i];
			}
			rms = sqrtf(rms / (float)AUDIO_BUFFER_SIZE);
			if (rms > 1200.0f) {
				highEnergyCount++;
			} else {
				highEnergyCount = 0;
			}
			if (highEnergyCount > 5) {
				alert_data_t alert = {};
				strncpy(alert.device_id, DEVICE_ID, sizeof(alert.device_id) - 1);
				strncpy(alert.location, DEVICE_LOCATION, sizeof(alert.location) - 1);
				strncpy(alert.audio_text, "help", sizeof(alert.audio_text) - 1);
				alert.timestamp = (int64_t)esp_timer_get_time();
				alert.confidence = 0.8f;
				xQueueSend(alertQueue, &alert, 0);
				highEnergyCount = 0;
			}
		}
		vTaskDelay(pdMS_TO_TICKS(10));
	}
}
