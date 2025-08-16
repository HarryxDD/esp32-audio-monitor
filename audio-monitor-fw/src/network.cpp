#include <WiFi.h>
#include <HTTPClient.h>
#include "config.h"
#include "network.h"

extern QueueHandle_t alertQueue;

static bool s_apFallback = false;

void wifiInit() {
	WiFi.mode(WIFI_STA);
	WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
	Serial.print("Connecting to WiFi SSID: ");
	Serial.println(WIFI_SSID);
	unsigned long start = millis();
	while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
		Serial.print(".");
		delay(500);
	}
	Serial.println();
	if (WiFi.status() == WL_CONNECTED) {
		Serial.print("WiFi connected. IP: ");
		Serial.println(WiFi.localIP());
		s_apFallback = false;
	} else {
		Serial.println("WiFi connection timeout. Starting fallback AP.");
		WiFi.mode(WIFI_AP);
		const char *apPass = "esp32audio"; // >= 8 chars
		const char *apSsid = "AudioMonitor-" DEVICE_ID;
		bool ok = WiFi.softAP(apSsid, apPass);
		IPAddress apIP = WiFi.softAPIP();
		Serial.print("AP start "); Serial.println(ok ? "OK" : "FAIL");
		Serial.print("AP SSID: "); Serial.println(apSsid);
		Serial.print("AP PASS: "); Serial.println(apPass);
		Serial.print("AP IP: "); Serial.println(apIP);
		s_apFallback = true;
	}
}

void wifiReconnect() {
	if (s_apFallback) return; // Do not attempt reconnect when in AP mode
	if (WiFi.status() == WL_CONNECTED) return;
	Serial.println("WiFi reconnecting...");
	WiFi.disconnect();
	WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

static String escapeJson(const char *s) {
	String out = "";
	for (const char *p = s; *p; ++p) {
		char c = *p;
		switch (c) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default: out += c; break;
		}
	}
	return out;
}

bool sendAlertToHub(const alert_data_t *alert) {
	if (WiFi.status() != WL_CONNECTED) return false;
	HTTPClient http;
	String url = String("http://") + HUB_IP + ":" + String(HUB_PORT) + "/alert";
	if (!http.begin(url)) return false;
	http.addHeader("Content-Type", "application/json");
	String body = String("{\"device_id\":\"") + escapeJson(alert->device_id) +
		"\",\"location\":\"" + escapeJson(alert->location) +
		"\",\"audio_text\":\"" + escapeJson(alert->audio_text) +
		"\",\"timestamp\":" + String((long long)alert->timestamp) +
		",\"confidence\":" + String(alert->confidence, 3) +
		"}";
	int code = http.POST(body);
	http.end();
	return code > 0 && code < 400;
}

bool sendAlertToCloud(const alert_data_t *alert) {
	(void)alert;
	return true;
}

void sendHeartbeat() {
	if (WiFi.status() != WL_CONNECTED) return;
	HTTPClient http;
	String url = String("http://") + HUB_IP + ":" + String(HUB_PORT) + "/heartbeat";
	if (!http.begin(url)) return;
	http.addHeader("Content-Type", "application/json");
	String body = String("{\"device_id\":\"") + escapeJson(DEVICE_ID) + "\"}";
	(void)http.POST(body);
	http.end();
}

void networkCommunicationTask(void *pvParameters) {
	(void)pvParameters;
	alert_data_t alert;
	for (;;) {
		if (xQueueReceive(alertQueue, &alert, pdMS_TO_TICKS(1000)) == pdTRUE) {
			sendAlertToHub(&alert);
			sendAlertToCloud(&alert);
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}
}
