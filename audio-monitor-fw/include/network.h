#ifndef NETWORK_H
#define NETWORK_H

#include <Arduino.h>

typedef struct {
    char device_id[32];
    char location[64]; 
    char audio_text[512];
    int64_t timestamp;
    float confidence;
} alert_data_t;

void wifiInit();
void wifiReconnect();
bool sendAlertToHub(const alert_data_t *alert);
bool sendAlertToCloud(const alert_data_t *alert);
void sendHeartbeat();
void networkCommunicationTask(void *pvParameters);

#endif
