
#include <Arduino.h>
#include <ESP_I2S.h>
#include <praneeth2231-project-1_inferencing.h>
#include <math.h>
#include <string.h>

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <time.h>

// ========================================
// WIFI CONFIGURATION
// ========================================

const char* WIFI_SSID = "OnePlus Nord CE 2 Lite 5G";
const char* WIFI_PASSWORD = "AKTM@2231";

// ========================================
// TELEGRAM CONFIGURATION
// ========================================

#define BOT_TOKEN "9187398551:AAEtbtVKarlvvplK4XfA4rgr5rKxhfQdLQM"
#define CHAT_ID "5894540112"

WiFiClientSecure secured_client;

UniversalTelegramBot bot(
    BOT_TOKEN,
    secured_client
);

// Telegram alert interval: 30 seconds
#define ALERT_INTERVAL 30000UL

unsigned long lastAlertTime = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long lastTelegramAttempt = 0;

bool alertSent = false;
bool startupSent = false;
bool telegramAttempted = false;

// ========================================
// PIN CONFIGURATION
// ========================================

#define I2S_SCK 26
#define I2S_WS  25
#define I2S_SD  33
#define BUZZER  32

// ========================================
// DETECTION SETTINGS
// ========================================

#define AUDIO_GAIN 1.0f
#define CONFIDENCE_THRESHOLD 0.60f
#define REQUIRED_DETECTIONS 1

#define BUZZER_ACTIVE_LOW false

// ========================================
// GLOBAL VARIABLES
// ========================================

I2SClass I2S;

static int16_t audioBuffer[
    EI_CLASSIFIER_RAW_SAMPLE_COUNT
];

static int32_t i2sBuffer[512];

int detectionCount = 0;

// ========================================
// BUZZER CONTROL
// ========================================

void setBuzzer(bool state) {

  if (BUZZER_ACTIVE_LOW) {

    digitalWrite(
        BUZZER,
        state ? LOW : HIGH
    );

  } else {

    digitalWrite(
        BUZZER,
        state ? HIGH : LOW
    );
  }
}

// ========================================
// CONNECT WIFI
// ========================================

void connectWiFi() {

  Serial.println();
  Serial.println("Connecting to WiFi...");

  WiFi.mode(WIFI_STA);

  WiFi.setAutoReconnect(true);

  WiFi.begin(
      WIFI_SSID,
      WIFI_PASSWORD
  );

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < 15000UL) {

    delay(500);

    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println();
    Serial.println("WiFi Connected!");

    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

  } else {

    Serial.println();
    Serial.println("WiFi Connection Failed");

    Serial.println(
        "Local detection will continue"
    );
  }
}

// ========================================
// AUTOMATIC WIFI RECONNECTION
// ========================================

void checkWiFi() {

  if (WiFi.status() == WL_CONNECTED) {

    return;
  }

  if (millis() - lastWiFiAttempt >= 10000UL) {

    lastWiFiAttempt = millis();

    Serial.println("Reconnecting WiFi...");

    WiFi.reconnect();
  }
}

// ========================================
// TELEGRAM CONNECTION CHECK
// ========================================

bool telegramReady() {

  if (WiFi.status() != WL_CONNECTED) {

    return false;
  }

  // Valid time is required for secure HTTPS

  if (time(nullptr) < 1700000000) {

    Serial.println(
        "Waiting for time synchronization"
    );

    return false;
  }

  return true;
}

// ========================================
// STARTUP TELEGRAM NOTIFICATION
// ========================================

void sendStartupMessage() {

  if (startupSent || !telegramReady()) {

    return;
  }

  if (telegramAttempted &&
      millis() - lastTelegramAttempt < 10000UL) {

    return;
  }

  telegramAttempted = true;

  lastTelegramAttempt = millis();

  String message = "";

  message += "🌳 TREE PROTECTION SYSTEM\n\n";

  message += "System started successfully!\n\n";

  message += "ESP32: Online\n";

  message += "Microphone: Active\n";

  message += "TinyML Model: Ready\n";

  message += "Buzzer: Ready\n";

  message += "Telegram Alerts: Enabled\n\n";

  message += "Monitoring tree-cutting sounds...";

  bool sent = bot.sendMessage(
      CHAT_ID,
      message,
      ""
  );

  if (sent) {

    startupSent = true;

    Serial.println(
        "Telegram startup message sent!"
    );

  } else {

    Serial.println(
        "Telegram startup message failed"
    );
  }
}

// ========================================
// SEND TELEGRAM CUTTING ALERT
// ========================================

void sendTelegramAlert(float confidence) {

  if (!telegramReady()) {

    Serial.println(
        "Telegram unavailable"
    );

    return;
  }

  unsigned long currentTime = millis();

  // Prevent repeated alerts

  if (alertSent &&
      currentTime - lastAlertTime < ALERT_INTERVAL) {

    Serial.println(
        "Telegram alert cooldown active"
    );

    return;
  }

  Serial.println("Sending Telegram alert...");

  String message = "";

  message += "🚨 TREE CUTTING ALERT 🚨\n\n";

  message += "🌳 Tree-cutting sound detected!\n\n";

  message += "Detected Class: Cutting\n";

  message += "Confidence: ";

  message += String(
      confidence * 100.0f,
      2
  );

  message += "%\n";

  message += "Buzzer: Activated\n";

  message += "Status: WARNING\n\n";

  message += "⚠️ Possible tree cutting detected.";

  message += "\nPlease check your surroundings immediately.";

  bool sent = bot.sendMessage(
      CHAT_ID,
      message,
      ""
  );

  if (sent) {

    alertSent = true;

    lastAlertTime = millis();

    Serial.println(
        "TELEGRAM ALERT SENT SUCCESSFULLY!"
    );

  } else {

    Serial.println(
        "FAILED TO SEND TELEGRAM ALERT"
    );
  }
}

// ========================================
// EDGE IMPULSE CALLBACK
// ========================================

int audio_get_data(
    size_t offset,
    size_t length,
    float *out_ptr) {

  for (size_t i = 0; i < length; i++) {

    out_ptr[i] =
        (float)audioBuffer[offset + i];
  }

  return 0;
}

// ========================================
// CAPTURE AUDIO
// ========================================

bool captureAudio() {

  size_t collected = 0;

  double sum = 0;

  double squares = 0;

  int32_t peak = 0;

  while (collected <
         EI_CLASSIFIER_RAW_SAMPLE_COUNT) {

    size_t remaining =
        EI_CLASSIFIER_RAW_SAMPLE_COUNT -
        collected;

    size_t frames =
        remaining > 256 ? 256 : remaining;

    size_t bytesRead = I2S.readBytes(

        (char *)i2sBuffer,

        frames * 2 * sizeof(int32_t)
    );

    if (bytesRead == 0 ||
        bytesRead % (2 * sizeof(int32_t)) != 0) {

      Serial.println(
          "ERROR: Invalid I2S data"
      );

      return false;
    }

    size_t count =
        bytesRead / (2 * sizeof(int32_t));

    for (size_t i = 0; i < count; i++) {

      // Use LEFT microphone channel

      int32_t sample =
          i2sBuffer[i * 2] >> 16;

      audioBuffer[collected] =
          (int16_t)sample;

      sum += sample;

      squares += (double)sample * sample;

      if (abs(sample) > peak) {

        peak = abs(sample);
      }

      collected++;
    }
  }

  // ========================================
  // CALCULATE AUDIO LEVEL
  // ========================================

  double mean = sum / collected;

  float rms = sqrt(fmax(

      0.0,

      squares / collected - mean * mean
  ));

  // ========================================
  // REMOVE DC OFFSET AND APPLY GAIN
  // ========================================

  size_t clipped = 0;

  for (size_t i = 0; i < collected; i++) {

    int32_t sample = (int32_t)(

        (audioBuffer[i] - mean) * AUDIO_GAIN
    );

    if (sample > 32767) {

      sample = 32767;

      clipped++;
    }

    if (sample < -32768) {

      sample = -32768;

      clipped++;
    }

    audioBuffer[i] = (int16_t)sample;
  }

  Serial.println();

  Serial.println("==============================");

  Serial.print("Sound Level RMS: ");

  Serial.println(rms);

  Serial.print("Audio Peak: ");

  Serial.println(peak);

  Serial.print("Audio Gain: ");

  Serial.println(AUDIO_GAIN);

  Serial.print("Clipped Samples: ");

  Serial.println(clipped);

  Serial.print("Clipping Percentage: ");

  Serial.print(

      100.0f * clipped / collected,

      2
  );

  Serial.println("%");

  Serial.print("Total Samples: ");

  Serial.println(collected);

  if (rms < 1.0f) {

    Serial.println(
        "WARNING: No microphone signal"
    );
  }

  return true;
}

// ========================================
// DISCARD QUEUED MICROPHONE AUDIO
// ========================================

void discardAudio() {

  size_t discardFrames =
      EI_CLASSIFIER_FREQUENCY / 5;

  while (discardFrames > 0) {

    size_t frames =
        discardFrames > 256 ?
        256 : discardFrames;

    size_t bytesRead = I2S.readBytes(

        (char *)i2sBuffer,

        frames * 2 * sizeof(int32_t)
    );

    size_t received =
        bytesRead / (2 * sizeof(int32_t));

    if (received == 0) {

      break;
    }

    discardFrames -= received;
  }
}

// ========================================
// SETUP
// ========================================

void setup() {

  Serial.begin(115200);

  delay(1500);

  pinMode(BUZZER, OUTPUT);

  setBuzzer(false);

  Serial.println();

  Serial.println("================================");

  Serial.println(
      "TREE CUTTING DETECTION SYSTEM"
  );

  Serial.println(
      "TINYML + TELEGRAM NOTIFICATIONS"
  );

  Serial.println("================================");

  Serial.print("Sampling Frequency: ");

  Serial.println(EI_CLASSIFIER_FREQUENCY);

  Serial.print("Required Samples: ");

  Serial.println(
      EI_CLASSIFIER_RAW_SAMPLE_COUNT
  );

  Serial.print("Free Heap: ");

  Serial.println(ESP.getFreeHeap());

  // ========================================
  // INITIALIZE WIFI
  // ========================================

  connectWiFi();

  // Secure Telegram HTTPS connection

  secured_client.setCACert(
      TELEGRAM_CERTIFICATE_ROOT
  );

  // Synchronize time for HTTPS

  configTime(
      0,
      0,
      "pool.ntp.org",
      "time.nist.gov"
  );

  // ========================================
  // CONFIGURE MICROPHONE
  // ========================================

  I2S.setPins(

      I2S_SCK,

      I2S_WS,

      -1,

      I2S_SD
  );

  // Initialize stereo reception
  // Only LEFT microphone channel is used

  if (!I2S.begin(

      I2S_MODE_STD,

      EI_CLASSIFIER_FREQUENCY,

      I2S_DATA_BIT_WIDTH_32BIT,

      I2S_SLOT_MODE_STEREO,

      I2S_STD_SLOT_BOTH)) {

    Serial.println(
        "Microphone initialization failed"
    );

    while (true) {

      delay(1000);
    }
  }

  Serial.println(
      "INMP441 initialized successfully"
  );

  Serial.println(
      "TinyML model ready"
  );

  Serial.println(
      "Monitoring started..."
  );

  // Send Telegram startup notification

  sendStartupMessage();
}

// ========================================
// MAIN LOOP
// ========================================

void loop() {

  setBuzzer(false);

  // Check WiFi connectivity

  checkWiFi();

  // Send startup message once

  sendStartupMessage();

  Serial.println("Listening...");

  if (!captureAudio()) {

    detectionCount = 0;

    delay(200);

    return;
  }

  // ========================================
  // PREPARE MODEL INPUT
  // ========================================

  signal_t signal;

  signal.total_length =
      EI_CLASSIFIER_RAW_SAMPLE_COUNT;

  signal.get_data = &audio_get_data;

  ei_impulse_result_t result = {};

  Serial.println(
      "Running TinyML inference..."
  );

  EI_IMPULSE_ERROR error =

      run_classifier(
          &signal,
          &result,
          false
      );

  if (error != EI_IMPULSE_OK) {

    Serial.print("Inference Error: ");

    Serial.println((int)error);

    detectionCount = 0;

    delay(200);

    return;
  }

  // ========================================
  // CLASSIFICATION RESULTS
  // ========================================

  float cuttingConfidence = 0.0f;

  float highestConfidence = 0.0f;

  const char *predictedLabel = "unknown";

  bool cuttingLabelFound = false;

  Serial.println(
      "------ PREDICTIONS ------"
  );

  for (size_t i = 0;

       i < EI_CLASSIFIER_LABEL_COUNT;

       i++) {

    const char *label =
        result.classification[i].label;

    float confidence =
        result.classification[i].value;

    Serial.print(label);

    Serial.print(": ");

    Serial.print(
        confidence * 100.0f,
        2
    );

    Serial.println("%");

    if (confidence > highestConfidence) {

      highestConfidence = confidence;

      predictedLabel = label;
    }

    if (strcmp(label, "cutting") == 0) {

      cuttingConfidence = confidence;

      cuttingLabelFound = true;
    }
  }

  if (!cuttingLabelFound) {

    Serial.println(
        "WARNING: cutting label not found"
    );
  }

  Serial.print("Predicted Class: ");

  Serial.println(predictedLabel);

  Serial.print("Cutting Confidence: ");

  Serial.print(
      cuttingConfidence * 100.0f,
      2
  );

  Serial.println("%");

  // ========================================
  // DETECTION LOGIC
  // ========================================

  if (cuttingLabelFound &&

      strcmp(predictedLabel, "cutting") == 0 &&

      cuttingConfidence >= CONFIDENCE_THRESHOLD) {

    if (detectionCount < REQUIRED_DETECTIONS) {

      detectionCount++;
    }

  } else {

    detectionCount = 0;
  }

  Serial.print("Detection Count: ");

  Serial.println(detectionCount);

  // ========================================
  // BUZZER AND TELEGRAM CONTROL
  // ========================================

  if (detectionCount >= REQUIRED_DETECTIONS) {

    Serial.println(
        "****************************"
    );

    Serial.println(
        "TREE CUTTING DETECTED!"
    );

    Serial.println("BUZZER: ON");

    Serial.println(
        "****************************"
    );

    // Activate buzzer

    setBuzzer(true);

    delay(500);

    setBuzzer(false);

    // Send Telegram notification

    sendTelegramAlert(cuttingConfidence);

    // Discard old microphone audio

    discardAudio();

  } else {

    setBuzzer(false);

    Serial.println("Status: NORMAL");

    Serial.println("BUZZER: OFF");
  }

  // ========================================
  // PERFORMANCE INFORMATION
  // ========================================

  Serial.print("DSP Time: ");

  Serial.print(result.timing.dsp);

  Serial.println(" ms");

  Serial.print("Classification Time: ");

  Serial.print(result.timing.classification);

  Serial.println(" ms");

  Serial.print("WiFi Status: ");

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("CONNECTED");

  } else {

    Serial.println("DISCONNECTED");
  }

  Serial.print("Free Heap: ");

  Serial.println(ESP.getFreeHeap());

  Serial.println("==============================");
}