#include <WiFi.h>
#include <WebServer.h>
#include <math.h>
#include <cstring>
#include "config.h"
#include "http_server.h"
#include "audio_capture.h"

static WebServer server(80);

static void handlePing() {
	Serial.println("[HTTP] GET /ping");
	server.send(200, "text/plain", "pong");
}

static void writeUint32LE(uint8_t *buf, uint32_t value) {
	buf[0] = (uint8_t)(value & 0xFF);
	buf[1] = (uint8_t)((value >> 8) & 0xFF);
	buf[2] = (uint8_t)((value >> 16) & 0xFF);
	buf[3] = (uint8_t)((value >> 24) & 0xFF);
}

static void writeUint16LE(uint8_t *buf, uint16_t value) {
	buf[0] = (uint8_t)(value & 0xFF);
	buf[1] = (uint8_t)((value >> 8) & 0xFF);
}

static void sendWavFromPcm(const int16_t *pcm, size_t samples) {
	Serial.printf("[HTTP] send WAV samples=%u\n", (unsigned)samples);
	const uint32_t sampleRate = SAMPLE_RATE;
	const uint16_t bitsPerSample = 16;
	const uint16_t numChannels = 1;
	const uint32_t dataBytes = samples * (bitsPerSample / 8) * numChannels;
	const uint32_t wavSize = 44 + dataBytes;
	server.setContentLength(wavSize);
	server.send(200, "audio/wav", "");
	uint8_t header[44];
	memset(header, 0, sizeof(header));
	header[0] = 'R'; header[1] = 'I'; header[2] = 'F'; header[3] = 'F';
	writeUint32LE(&header[4], 36 + dataBytes);
	header[8] = 'W'; header[9] = 'A'; header[10] = 'V'; header[11] = 'E';
	header[12] = 'f'; header[13] = 'm'; header[14] = 't'; header[15] = ' ';
	writeUint32LE(&header[16], 16);
	writeUint16LE(&header[20], 1);
	writeUint16LE(&header[22], numChannels);
	writeUint32LE(&header[24], sampleRate);
	writeUint32LE(&header[28], sampleRate * numChannels * (bitsPerSample / 8));
	writeUint16LE(&header[32], numChannels * (bitsPerSample / 8));
	writeUint16LE(&header[34], bitsPerSample);
	header[36] = 'd'; header[37] = 'a'; header[38] = 't'; header[39] = 'a';
	writeUint32LE(&header[40], dataBytes);
	server.sendContent(reinterpret_cast<const char*>(header), sizeof(header));
	const size_t chunkSamples = 512;
	for (size_t i = 0; i < samples; ) {
		size_t n = (samples - i) < chunkSamples ? (samples - i) : chunkSamples;
		server.sendContent(reinterpret_cast<const char*>(pcm + i), n * sizeof(int16_t));
		i += n;
		yield();
	}
}

static void handleAudio() {
	Serial.println("[HTTP] GET /audio (test tone)");
	// Backward-compatible test tone
	const uint32_t sampleRate = SAMPLE_RATE; // 16000
	const uint16_t bitsPerSample = 16;
	const uint16_t numChannels = 1;
	const float durationSeconds = 1.0f;
	const uint32_t numSamples = (uint32_t)(sampleRate * durationSeconds);
	const uint32_t dataBytes = numSamples * (bitsPerSample / 8) * numChannels;
	const uint32_t wavSize = 44 + dataBytes;

	server.setContentLength(wavSize);
	server.send(200, "audio/wav", "");

	uint8_t header[44];
	memset(header, 0, sizeof(header));
	// RIFF header
	header[0] = 'R'; header[1] = 'I'; header[2] = 'F'; header[3] = 'F';
	writeUint32LE(&header[4], 36 + dataBytes);
	header[8] = 'W'; header[9] = 'A'; header[10] = 'V'; header[11] = 'E';
	// fmt chunk
	header[12] = 'f'; header[13] = 'm'; header[14] = 't'; header[15] = ' ';
	writeUint32LE(&header[16], 16); // PCM chunk size
	writeUint16LE(&header[20], 1); // PCM format
	writeUint16LE(&header[22], numChannels);
	writeUint32LE(&header[24], sampleRate);
	writeUint32LE(&header[28], sampleRate * numChannels * (bitsPerSample / 8));
	writeUint16LE(&header[32], numChannels * (bitsPerSample / 8));
	writeUint16LE(&header[34], bitsPerSample);
	// data chunk
	header[36] = 'd'; header[37] = 'a'; header[38] = 't'; header[39] = 'a';
	writeUint32LE(&header[40], dataBytes);

	server.sendContent(reinterpret_cast<const char*>(header), sizeof(header));

	// Stream samples in chunks to avoid large buffer
	const float twoPiF = 2.0f * 3.14159265359f * 440.0f; // 440 Hz
	const uint32_t chunkSamples = 512;
	int16_t samples[chunkSamples];
	for (uint32_t i = 0; i < numSamples; ) {
		uint32_t n = min(chunkSamples, numSamples - i);
		for (uint32_t j = 0; j < n; ++j) {
			float t = (float)(i + j) / (float)sampleRate;
			float s = sinf(twoPiF * t);
			samples[j] = (int16_t)(s * 3000.0f);
		}
		server.sendContent(reinterpret_cast<const char*>(samples), n * sizeof(int16_t));
		i += n;
		yield();
	}
}

static void handleRms() {
	char buf[64];
	snprintf(buf, sizeof(buf), "{\"rms\":%.2f}", (double)g_latestRms);
	// Noisy logs only every so often could be added; keep simple now
	server.send(200, "application/json", buf);
}

static void handleRecordStart() {
	uint32_t ms = 3000;
	if (server.hasArg("ms")) {
		ms = (uint32_t)server.arg("ms").toInt();
	}
	Serial.printf("[HTTP] GET /record/start ms=%u\n", (unsigned)ms);
	bool ok = audioStartRecording(ms);
	if (!ok || ms == 0) {
		Serial.println("[HTTP] /record/start -> 500 no_memory");
		server.send(500, "application/json", "{\"ok\":false,\"reason\":\"no_memory\"}");
		return;
	}
	char buf[64];
	snprintf(buf, sizeof(buf), "{\"ok\":true,\"accepted_ms\":%u}", (unsigned)ms);
	Serial.printf("[HTTP] /record/start -> 200 accepted_ms=%u\n", (unsigned)ms);
	server.send(200, "application/json", buf);
}

static void handleRecordStop() {
	Serial.println("[HTTP] GET /record/stop");
	bool ok = audioStopRecording();
	Serial.printf("[HTTP] /record/stop -> %d\n", ok ? 200 : 500);
	server.send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

static void handleRecordWav() {
	Serial.println("[HTTP] GET /record.wav");
	if (!audioHasRecording()) {
		Serial.println("[HTTP] /record.wav -> 404 no recording");
		server.send(404, "text/plain", "no recording");
		return;
	}
	const int16_t *pcm = audioGetRecordedBuffer();
	size_t samples = audioGetRecordedSamples();
	Serial.printf("[HTTP] /record.wav streaming samples=%u\n", (unsigned)samples);
	sendWavFromPcm(pcm, samples);
}

void httpServerInit() {
	Serial.println("[HTTP] Starting WebServer on port 80");
	server.on("/ping", HTTP_GET, handlePing);
	server.on("/audio", HTTP_GET, handleAudio);
	server.on("/rms", HTTP_GET, handleRms);
	server.on("/record/start", HTTP_GET, handleRecordStart);
	server.on("/record/stop", HTTP_GET, handleRecordStop);
	server.on("/record.wav", HTTP_GET, handleRecordWav);
	server.begin();
	Serial.println("[HTTP] WebServer started");
}

void httpServerLoop() {
	server.handleClient();
} 