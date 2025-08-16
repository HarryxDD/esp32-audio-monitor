#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "config.h"
#include "audio_capture.h"
#include "wake_word.h"
#include "network.h"
#include "led_control.h"
#include "http_server.h"

// Task handles
TaskHandle_t audioTaskHandle = NULL;
TaskHandle_t wakeWordTaskHandle = NULL;
TaskHandle_t networkTaskHandle = NULL;

// Queues for inter-task communication
QueueHandle_t audioQueue;
QueueHandle_t alertQueue;


void setup() {
	Serial.begin(115200);
	Serial.println("Starting Trans-Audio Monitor v" FIRMWARE_VERSION);
	
	// Initialize hardware
	ledInit();
	// ledSetColor(LED_BLUE);  // Initializing
	
	// Create queues
	audioQueue = xQueueCreate(10, sizeof(int16_t) * AUDIO_BUFFER_SIZE);
	alertQueue = xQueueCreate(5, sizeof(alert_data_t));
	
	if (audioQueue == NULL || alertQueue == NULL) {
		Serial.println("Failed to create queues");
		// ledSetColor(LED_RED);
		return;
	}
	
	// Initialize WiFi
	wifiInit();

	// Start simple HTTP server for Android app testing
	httpServerInit();
	
	// Initialize audio capture
	if (!audioCaptureInit()) {
		Serial.println("Failed to initialize audio capture");
		// ledSetColor(LED_RED);
		return;
	}
	
	// Initialize wake word detection
	if (!wakeWordInit()) {
		Serial.println("Failed to initialize wake word detection");
		// ledSetColor(LED_RED);
		return;
	}
	
	// Create tasks
	xTaskCreatePinnedToCore(
		audioCaptureTask,
		"AudioCapture",
		8192,
		NULL,
		5,
		&audioTaskHandle,
		0
	);
	
	xTaskCreatePinnedToCore(
		wakeWordDetectionTask,
		"WakeWordDetection", 
		8192,
		NULL,
		4,
		&wakeWordTaskHandle,
		1
	);
	
	xTaskCreatePinnedToCore(
		networkCommunicationTask,
		"NetworkComm",
		4096,
		NULL,
		3,
		&networkTaskHandle,
		0
	);
	
	Serial.println("All tasks created successfully");
	ledSetColor(LED_GREEN);  // Ready
}

void loop() {
	// Handle simple HTTP server
	httpServerLoop();

	// Main loop handles system monitoring
	static unsigned long lastHeartbeat = 0;
	
	if (millis() - lastHeartbeat > 30000) {  // 30 second heartbeat
		sendHeartbeat();
		lastHeartbeat = millis();
	}
	
	// Check WiFi connection
	if (WiFi.status() != WL_CONNECTED) {
		ledSetColor(LED_ORANGE);
		wifiReconnect();
	} else {
		ledSetColor(LED_GREEN);
	}
	
	delay(10);
}
