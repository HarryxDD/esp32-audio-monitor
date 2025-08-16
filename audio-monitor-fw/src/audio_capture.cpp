#include "audio_capture.h"
#include <driver/i2s.h>
#include <math.h>
#include <cstring>
#include <cstdlib>
#include "config.h"

extern QueueHandle_t audioQueue;

volatile float g_latestRms = 0.0f;

static bool s_isRecording = false;
static bool s_hasRecording = false;
static uint32_t s_recordRemainingMs = 0;
static int16_t *s_recordBuffer = nullptr;
static size_t s_recordCapacitySamples = 0;
static size_t s_recordWrittenSamples = 0;

static void freeRecordBuffer() {
	free(s_recordBuffer);
	s_recordBuffer = nullptr;
	s_recordCapacitySamples = 0;
	s_recordWrittenSamples = 0;
}

static void ensureRecordBuffer(uint32_t &durationMs) {
	// Try to allocate for requested duration, shrink on failure
	uint32_t maxMs = durationMs;
	if (maxMs > 5000) maxMs = 5000;
	uint32_t attemptMs = maxMs;
	Serial.printf("[REC] Request duration=%ums, free_heap=%u\n", (unsigned)durationMs, (unsigned)ESP.getFreeHeap());
	for (;;) {
		uint32_t neededSamples = (SAMPLE_RATE * attemptMs) / 1000;
		if (neededSamples == 0) { 
			Serial.println("[REC] neededSamples=0, abort");
			freeRecordBuffer(); durationMs = 0; return; 
		}
		Serial.printf("[REC] Attempt alloc %u ms (~%u samples, %u bytes)\n", (unsigned)attemptMs, (unsigned)neededSamples, (unsigned)(neededSamples * sizeof(int16_t)));
		int16_t *buf = (int16_t*)malloc(neededSamples * sizeof(int16_t));
		if (buf) {
			free(s_recordBuffer);
			s_recordBuffer = buf;
			s_recordCapacitySamples = neededSamples;
			s_recordWrittenSamples = 0;
			durationMs = attemptMs;
			Serial.printf("[REC] Alloc OK accepted_ms=%u, free_heap_now=%u\n", (unsigned)durationMs, (unsigned)ESP.getFreeHeap());
			return;
		}
		Serial.printf("[REC] Alloc FAIL at %u ms, free_heap=%u\n", (unsigned)attemptMs, (unsigned)ESP.getFreeHeap());
		if (attemptMs <= 500) { // do not go below 0.5s
			Serial.println("[REC] Minimum duration reached, giving up");
			freeRecordBuffer();
			durationMs = 0;
			return;
		}
		attemptMs = (attemptMs * 7) / 10; // reduce to 70%
	}
}

bool audioStartRecording(uint32_t durationMs) {
	uint32_t requestedMs = durationMs;
	ensureRecordBuffer(durationMs);
	if (!s_recordBuffer || s_recordCapacitySamples == 0) {
		Serial.printf("[REC] Start FAILED (requested=%u)\n", (unsigned)requestedMs);
		return false;
	}
	s_isRecording = true;
	s_hasRecording = false;
	s_recordWrittenSamples = 0;
	s_recordRemainingMs = durationMs;
	Serial.printf("[REC] Start OK requested=%u accepted=%u capacity_samples=%u\n", (unsigned)requestedMs, (unsigned)durationMs, (unsigned)s_recordCapacitySamples);
	return true;
}

bool audioStopRecording() {
	bool wasRecording = s_isRecording;
	s_isRecording = false;
	s_hasRecording = s_recordWrittenSamples > 0;
	Serial.printf("[REC] Stop called (wasRecording=%d) written_samples=%u (~%u ms)\n", wasRecording ? 1 : 0, (unsigned)s_recordWrittenSamples, (unsigned)((s_recordWrittenSamples * 1000ULL) / SAMPLE_RATE));
	return true;
}

bool audioIsRecording() { return s_isRecording; }
bool audioHasRecording() { return s_hasRecording; }
size_t audioGetRecordedSamples() { return s_recordWrittenSamples; }
const int16_t* audioGetRecordedBuffer() { return s_recordBuffer; }
uint32_t audioGetRecordCapacityMs() {
	return (uint32_t)((s_recordCapacitySamples * 1000ULL) / SAMPLE_RATE);
}

bool audioCaptureInit() {
	i2s_config_t i2s_config = {
		.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
		.sample_rate = SAMPLE_RATE,
		.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
		.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,  // Mono since L/R tied to GND
		.communication_format = I2S_COMM_FORMAT_STAND_I2S,
		.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
		.dma_buf_count = 4,
		.dma_buf_len = AUDIO_BUFFER_SIZE,
		.use_apll = false,
		.tx_desc_auto_clear = false,
		.fixed_mclk = 0
	};
	
	i2s_pin_config_t pin_config = {
		.bck_io_num = I2S_SCK_PIN,        // GPIO32
		.ws_io_num = I2S_WS_PIN,          // GPIO25  
		.data_out_num = I2S_PIN_NO_CHANGE,
		.data_in_num = I2S_SD_PIN         // GPIO33
	};
	
	esp_err_t result = i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
	if (result != ESP_OK) {
		Serial.printf("Failed to install I2S driver: %s\n", esp_err_to_name(result));
		return false;
	}
	
	result = i2s_set_pin(I2S_NUM_0, &pin_config);
	if (result != ESP_OK) {
		Serial.printf("Failed to set I2S pins: %s\n", esp_err_to_name(result));
		return false;
	}
	
	// Start I2S
	i2s_start(I2S_NUM_0);
	
	Serial.println("I2S Audio capture initialized successfully");
	return true;
}

void audioCaptureTask(void *pvParameters) {
	int16_t audioBuffer[AUDIO_BUFFER_SIZE];
	size_t bytesRead;
	
	Serial.println("Audio capture task started");
	
	while (1) {
		esp_err_t result = i2s_read(I2S_NUM_0, audioBuffer, 
							   sizeof(audioBuffer), &bytesRead, 
							   portMAX_DELAY);
		
		if (result == ESP_OK && bytesRead > 0) {
			// Calculate RMS for audio level monitoring
			float rms = 0;
			for (int i = 0; i < AUDIO_BUFFER_SIZE; i++) {
				rms += audioBuffer[i] * audioBuffer[i];
			}
			rms = sqrt(rms / AUDIO_BUFFER_SIZE);
			g_latestRms = rms;
			
			// Recording logic
			if (s_isRecording && s_recordBuffer) {
				size_t samples = bytesRead / sizeof(int16_t);
				size_t canWrite = s_recordCapacitySamples - s_recordWrittenSamples;
				size_t toWrite = samples < canWrite ? samples : canWrite;
				if (toWrite > 0) {
					memcpy(s_recordBuffer + s_recordWrittenSamples, audioBuffer, toWrite * sizeof(int16_t));
					s_recordWrittenSamples += toWrite;
				}
				// decrement remaining ms roughly by buffer duration
				uint32_t bufferMs = (uint32_t)((toWrite * 1000ULL) / SAMPLE_RATE);
				if (s_recordRemainingMs > bufferMs) s_recordRemainingMs -= bufferMs; else s_recordRemainingMs = 0;
				if (s_recordRemainingMs == 0 || s_recordWrittenSamples >= s_recordCapacitySamples) {
					Serial.printf("[REC] Auto-finish: remaining=%u, written=%u/%u samples\n", (unsigned)s_recordRemainingMs, (unsigned)s_recordWrittenSamples, (unsigned)s_recordCapacitySamples);
					s_isRecording = false;
					s_hasRecording = s_recordWrittenSamples > 0;
				}
			}
			
			// Only send to wake word detection if audio level is above threshold
			if (rms > 100) {  // Adjustable noise gate
				if (xQueueSend(audioQueue, audioBuffer, 0) != pdTRUE) {
					Serial.println("Audio queue full, dropping buffer");
				}
			}
		} else {
			Serial.printf("I2S read error: %s\n", esp_err_to_name(result));
			vTaskDelay(pdMS_TO_TICKS(10));
		}
		
		vTaskDelay(pdMS_TO_TICKS(5));  // Small delay to prevent watchdog
	}
}

void audioCaptureDeinit() {
	i2s_stop(I2S_NUM_0);
	i2s_driver_uninstall(I2S_NUM_0);
	Serial.println("Audio capture deinitialized");
}
