#ifndef CONFIG_H
#define CONFIG_H

// Device Configuration
#define DEVICE_ID "room_01"  // Unique per device
#define DEVICE_LOCATION "Living Room"
#define FIRMWARE_VERSION "1.0.0"

// Network Configuration
#define WIFI_SSID "DNA-WIFI-A474"
#define WIFI_PASSWORD "7tADYEhq"
#define HUB_IP "192.168.1.100"
#define HUB_PORT 8080
#define CLOUD_BACKUP_URL "https://your-api.herokuapp.com"

// Audio Configuration
#define SAMPLE_RATE 16000
#define AUDIO_BUFFER_SIZE 1024
#define WAKE_WORD_THRESHOLD 0.7
#define RECORDING_DURATION_MS 5000  // 5 seconds after wake word

// I2S Pin Configuration
#define I2S_SD_PIN GPIO_NUM_33
#define I2S_WS_PIN GPIO_NUM_25
#define I2S_SCK_PIN GPIO_NUM_32

// Status LED
#define LED_PIN 1
#define LED_COUNT 1

#endif
