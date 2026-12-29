#include <Arduino.h>
#include "esp_camera.h"
#include "img_converters.h"
#include "driver/ledc.h"
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <ctype.h>

// Fill in your Wi-Fi password and Discord webhook before uploading.
const char* ssid = "iPhone";
const char* password = "12345678";

// Paste the webhook URL from your own Discord text channel.
// Never publish the URL or include it in screenshots.
const char* discordWebhook = "https://discord.com/api/webhooks/1584211552926564486/Mt09y2EnjkvtOLnQ4-SNDxJFA1lRnV9l_rUxLIvBFYms1Vn5zfv9OxqM9mRyH1ajkTB1";

constexpr int PIR_PIN = 2;
constexpr unsigned long PIR_WARMUP_MS = 60000UL;
// Require continuous HIGH for 4 seconds (change to 3000 or 5000 if needed).
constexpr unsigned long PIR_HOLD_MS = 2000UL;
// Prefer 320 x 240, fall back to 240 x 176 only after QVGA reinit fails.
constexpr framesize_t PHOTO_SIZE = FRAMESIZE_QVGA;
constexpr bool ALLOW_HQVGA_FALLBACK = true;
constexpr size_t JPEG_BUFFER_BYTES = 16 * 1024;
static framesize_t activePhotoSize = PHOTO_SIZE;

// Reserve JPEG memory only during image encoding and uploading.
static uint8_t* jpgBuffer = nullptr;
static size_t jpgCapacity = 0;
static size_t jpgLength = 0;
static bool jpgOverflow = false;
static unsigned long pirStartMs = 0;
static bool pirReady = false;
static bool lastPirState = false;
static bool pirHighTiming = false;
static unsigned long pirHighStartMs = 0;
static uint32_t motionCount = 0;
static const char* discordStatus = "Waiting for motion";
static bool discordPending = false;
static unsigned long discordQueuedAt = 0;
static uint32_t discordEvent = 0;
static bool cameraReady = false;
static bool wifiAnnounced = false;
static bool clockRequested = false;
static bool clockAnnounced = false;
static unsigned long lastWiFiLogAt = 0;
static unsigned long lastNtpRequestAt = 0;
static volatile uint16_t lastWiFiDisconnectReason = 0;

// Trust anchors for Discord HTTPS. Update if the server changes its CA chain.
static const char DISCORD_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi
QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR
HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D
9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8
p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo
27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w
Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw
TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl
qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH
szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8
Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk
MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92
wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p
aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN
VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb
C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe
QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy
h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4
7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J
ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef
MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/
Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT
6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ
0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm
2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb
bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDdTCCAl2gAwIBAgILBAAAAAABFUtaw5QwDQYJKoZIhvcNAQEFBQAwVzELMAkG
A1UEBhMCQkUxGTAXBgNVBAoTEEdsb2JhbFNpZ24gbnYtc2ExEDAOBgNVBAsTB1Jv
b3QgQ0ExGzAZBgNVBAMTEkdsb2JhbFNpZ24gUm9vdCBDQTAeFw05ODA5MDExMjAw
MDBaFw0yODAxMjgxMjAwMDBaMFcxCzAJBgNVBAYTAkJFMRkwFwYDVQQKExBHbG9i
YWxTaWduIG52LXNhMRAwDgYDVQQLEwdSb290IENBMRswGQYDVQQDExJHbG9iYWxT
aWduIFJvb3QgQ0EwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDaDuaZ
jc6j40+Kfvvxi4Mla+pIH/EqsLmVEQS98GPR4mdmzxzdzxtIK+6NiY6arymAZavp
xy0Sy6scTHAHoT0KMM0VjU/43dSMUBUc71DuxC73/OlS8pF94G3VNTCOXkNz8kHp
1Wrjsok6Vjk4bwY8iGlbKk3Fp1S4bInMm/k8yuX9ifUSPJJ4ltbcdG6TRGHRjcdG
snUOhugZitVtbNV4FpWi6cgKOOvyJBNPc1STE4U6G7weNLWLBYy5d4ux2x8gkasJ
U26Qzns3dLlwR5EiUWMWea6xrkEmCMgZK9FGqkjWZCrXgzT/LCrBbBlDSgeF59N8
9iFo7+ryUp9/k5DPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNVHRMBAf8E
BTADAQH/MB0GA1UdDgQWBBRge2YaRQ2XyolQL30EzTSo//z9SzANBgkqhkiG9w0B
AQUFAAOCAQEA1nPnfE920I2/7LqivjTFKDK1fPxsnCwrvQmeU79rXqoRSLblCKOz
yj1hTdNGCbM+w6DjY1Ub8rrvrTnhQ7k4o+YviiY776BQVvnGCv04zcQLcFGUl5gE
38NflNUVyRRBnMRddWQVDf9VMOyGj/8N7yy5Y0b2qvzfvGn9LhJIZJrglfCm7ymP
AbEVtQwdpf5pLGkkeB6zpxxxYu7KyJesF12KwvhHhm4qxFYxldBniYUr+WymXUad
DKqC5JlR3XC321Y9YeRq4VzW9v493kHMB65jUr9TU/Qr6cf9tveCX4XSQRjbgbME
HMUfpIBvFSDJ3gyICh3WZlXi/EjJKSZp4A==
-----END CERTIFICATE-----
)PEM";

static const char DISCORD_HOST[] = "discord.com";
static const char BOUNDARY[] = "ESP32S3VisitorAlertBoundaryA37f591c";
constexpr unsigned long DISCORD_QUEUE_TIMEOUT_MS = 45000UL;
constexpr time_t MIN_VALID_TIME = 1735689600; // 2025-01-01 UTC


// Free the output before reserving another large camera DMA buffer.
void freeJpegBuffer() {
  free(jpgBuffer);
  jpgBuffer = nullptr;
  jpgCapacity = 0;
  jpgLength = 0;
  jpgOverflow = false;
}

// Keep one output allocation; reduce its size if contiguous heap is limited.
bool allocateJpegBuffer() {
  freeJpegBuffer();
  const size_t capacities[] = {JPEG_BUFFER_BYTES, 12 * 1024, 8 * 1024};

  for (size_t capacity : capacities) {
    if (capacity > JPEG_BUFFER_BYTES) continue;
    jpgBuffer = (uint8_t*)malloc(capacity);
    if (jpgBuffer) {
      jpgCapacity = capacity;
      Serial.printf("JPEG output allocated: %u bytes\n", (unsigned)jpgCapacity);
      return true;
    }
  }

  Serial.println("JPEG output allocation failed");
  return false;
}

void logDmaHeap() {
  Serial.printf("DMA heap: %u bytes, largest DMA block: %u bytes\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
}

// Save JPEG chunks without allocating a 128 KB output buffer.
size_t saveJpegChunk(void* arg, size_t index,
                    const void* data, size_t len) {
  (void)arg;
  if (len == 0) return 0;

  if (!jpgBuffer || !data || jpgOverflow ||
      index > jpgCapacity ||
      len > jpgCapacity - index) {
    jpgOverflow = true;
    return 0;
  }

  memcpy(jpgBuffer + index, data, len);
  jpgLength = index + len;
  return len;
}

// Encode and validate one JPEG without creating another output buffer.
bool encodeFrame(camera_fb_t* fb, uint8_t quality) {
  jpgLength = 0;
  jpgOverflow = false;
  bool success = frame2jpg_cb(fb, quality, saveJpegChunk, nullptr);

  return success && !jpgOverflow && jpgLength >= 4 &&
         jpgBuffer[0] == 0xFF && jpgBuffer[1] == 0xD8 &&
         jpgBuffer[jpgLength - 2] == 0xFF &&
         jpgBuffer[jpgLength - 1] == 0xD9;
}

// Capture a fresh color frame and convert it to JPEG in RAM.
bool capturePhoto() {
  freeJpegBuffer();

  // With one frame buffer, the first queued frame may be old.
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Camera capture failed");
    return false;
  }
  esp_camera_fb_return(fb);

  fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Fresh frame capture failed");
    return false;
  }

  Serial.printf("Captured: %u x %u, RGB565 bytes: %u\n",
                (unsigned)fb->width, (unsigned)fb->height, (unsigned)fb->len);
  Serial.printf("Free heap: %u bytes, largest: %u bytes\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  // Allocate only after the camera has reserved its frame and DMA buffers.
  if (!allocateJpegBuffer()) {
    esp_camera_fb_return(fb);
    return false;
  }

  // Preserve the full resolution; lower quality only if the JPEG is too large.
  const uint8_t qualities[] = {60, 45, 30, 20};
  bool success = false;
  uint8_t usedQuality = 0;

  for (uint8_t quality : qualities) {
    if (encodeFrame(fb, quality)) {
      success = true;
      usedQuality = quality;
      break;
    }
    if (!jpgOverflow) break;
    Serial.printf("JPEG buffer full at quality %u; reducing quality\n",
                  (unsigned)quality);
  }

  esp_camera_fb_return(fb);

  if (!success) {
    Serial.println(jpgOverflow ? "JPEG buffer full at all qualities" :
                                 "JPEG conversion failed");
    freeJpegBuffer();
    return false;
  }

  Serial.printf("Visitor photo saved: %u bytes, quality %u\n",
                (unsigned)jpgLength, (unsigned)usedQuality);
  return true;
}

// Accept only the normal Discord webhook URL format.
bool validWebhookURL(const char* url) {
  const char prefix[] = "https://discord.com/api/webhooks/";
  if (strncmp(url, prefix, strlen(prefix)) != 0 ||
      strlen(url) > 380) return false;

  const char* p = url + strlen(prefix);
  if (!isdigit((unsigned char)*p)) return false;
  while (isdigit((unsigned char)*p)) ++p;
  if (*p != '/') return false;
  ++p;
  if (*p == '\0') return false;

  for (; *p; ++p) {
    if (!isalnum((unsigned char)*p) &&
        *p != '-' && *p != '_' && *p != '.') return false;
  }
  return true;
}

// Write in small chunks instead of building a second JPEG-sized buffer.
bool writeAll(WiFiClientSecure& client, const uint8_t* data, size_t length) {
  while (length > 0) {
    size_t chunk = length > 1024 ? 1024 : length;
    size_t sent = client.write(data, chunk);
    if (sent == 0 || sent > chunk) return false;
    data += sent;
    length -= sent;
    delay(1);
  }
  return true;
}

bool writeText(WiFiClientSecure& client, const char* text) {
  return writeAll(client, (const uint8_t*)text, strlen(text));
}

// Read only the HTTP status line; never allocate a large response String.
int readHttpStatus(WiFiClientSecure& client) {
  char line[128];
  size_t n = 0;
  unsigned long start = millis();
  while (millis() - start < 12000UL) {
    while (client.available()) {
      int c = client.read();
      if (c < 0) break;
      if (c == '\n') {
        line[n] = '\0';
        int code = -1;
        if (sscanf(line, "HTTP/%*s %d", &code) == 1) return code;
        return -1;
      }
      if (n >= sizeof(line) - 1) return -1;
      line[n++] = (char)c;
    }
    if (!client.connected() && !client.available()) return -1;
    delay(5);
  }
  return -1;
}

// Upload the existing JPEG buffer as multipart/form-data over verified TLS.
bool sendDiscordPhoto(uint32_t eventNumber) {
  if (!jpgBuffer || jpgLength == 0 || !validWebhookURL(discordWebhook)) {
    discordStatus = "Invalid webhook or no photo";
    Serial.println(discordStatus);
    return false;
  }
  if (WiFi.status() != WL_CONNECTED) {
    discordStatus = "WiFi disconnected";
    Serial.println(discordStatus);
    return false;
  }

  char first[512];
  char last[80];
  char header[720];

  int firstLen = snprintf(first, sizeof(first),
      "--%s\r\n"
      "Content-Disposition: form-data; name=\"payload_json\"\r\n"
      "Content-Type: application/json\r\n\r\n"
      "{\"content\":\"Visitor Alert: PIR HIGH for at least %lu ms! Event #%lu\","
      "\"allowed_mentions\":{\"parse\":[]}}\r\n"
      "--%s\r\n"
      "Content-Disposition: form-data; name=\"files[0]\"; filename=\"visitor.jpg\"\r\n"
      "Content-Type: image/jpeg\r\n\r\n",
      BOUNDARY, PIR_HOLD_MS, (unsigned long)eventNumber, BOUNDARY);
  int lastLen = snprintf(last, sizeof(last), "\r\n--%s--\r\n", BOUNDARY);

  if (firstLen <= 0 || firstLen >= (int)sizeof(first) ||
      lastLen <= 0 || lastLen >= (int)sizeof(last)) {
    discordStatus = "Multipart format failed";
    Serial.println(discordStatus);
    return false;
  }

  size_t bodyLength = (size_t)firstLen + jpgLength + (size_t)lastLen;
  const char* path = discordWebhook + strlen("https://discord.com");
  int headerLen = snprintf(header, sizeof(header),
      "POST %s?wait=true HTTP/1.1\r\n"
      "Host: discord.com\r\n"
      "User-Agent: ESP32S3-VisitorAlert/1.0\r\n"
      "Content-Type: multipart/form-data; boundary=%s\r\n"
      "Content-Length: %u\r\n"
      "Connection: close\r\n\r\n",
      path, BOUNDARY, (unsigned)bodyLength);
  if (headerLen <= 0 || headerLen >= (int)sizeof(header)) {
    discordStatus = "HTTP request format failed";
    Serial.println(discordStatus);
    return false;
  }

  Serial.printf("Discord upload: %u JPEG bytes\n", (unsigned)jpgLength);
  Serial.printf("Heap before TLS: %u bytes, largest: %u bytes\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  WiFiClientSecure client;
  client.setCACert(DISCORD_CA);
  client.setHandshakeTimeout(10);

  // Do not disable certificate verification or log the secret URL.
  if (!client.connect(DISCORD_HOST, 443, 8000)) {
    discordStatus = "HTTPS connection failed";
    Serial.println(discordStatus);
    char errorBuffer[128] = {};
    int errorCode = client.lastError(errorBuffer, sizeof(errorBuffer));
    Serial.printf("TLS error code: %d\n", errorCode);
    Serial.printf("TLS error: %s\n", errorBuffer);
    Serial.printf("Heap after TLS failure: %u bytes, largest: %u bytes\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    client.stop();
    return false;
  }

  bool written = writeText(client, header) &&
                 writeText(client, first) &&
                 writeAll(client, jpgBuffer, jpgLength) &&
                 writeText(client, last);
  if (!written) {
    discordStatus = "Discord upload failed";
    Serial.println(discordStatus);
    client.stop();
    return false;
  }

  int code = readHttpStatus(client);
  client.stop();
  Serial.printf("Discord HTTP status: %d\n", code);

  if (code == 200 || code == 204) {
    discordStatus = "Discord photo sent";
    Serial.println("Discord photo sent successfully!");
    return true;
  }

  if (code == 401 || code == 403 || code == 404) {
    discordStatus = "Check Discord webhook and permissions";
  } else if (code == 429) {
    discordStatus = "Discord rate limited";
  } else if (code == -1) {
    discordStatus = "No Discord response";
  } else {
    discordStatus = "Discord HTTP error";
  }
  Serial.println(discordStatus);
  return false;
}

// Stop the manually generated clock and place the sensor in power-down.
void powerDownCamera() {
  digitalWrite(21, HIGH);
  digitalWrite(18, LOW);
  ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
}

// Allocate the camera at boot, before Wi-Fi, or after HTTPS has closed.
bool initializeCamera() {
  if (cameraReady) return true;
  // Preserve the working camera power and clock configuration.
  pinMode(21, OUTPUT);
  digitalWrite(21, LOW);

  pinMode(18, OUTPUT);
  digitalWrite(18, LOW);

  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.timer_num = LEDC_TIMER_0;
  timer.duty_resolution = LEDC_TIMER_1_BIT;
  timer.freq_hz = 20000000;
  timer.clk_cfg = LEDC_AUTO_CLK;

  if (ledc_timer_config(&timer) != ESP_OK) {
    Serial.println("XCLK timer failed!");
    powerDownCamera();
    return false;
  }

  ledc_channel_config_t channel = {};
  channel.gpio_num = 15;
  channel.speed_mode = LEDC_LOW_SPEED_MODE;
  channel.channel = LEDC_CHANNEL_0;
  channel.timer_sel = LEDC_TIMER_0;
  channel.duty = 1;

  if (ledc_channel_config(&channel) != ESP_OK) {
    Serial.println("XCLK channel failed!");
    powerDownCamera();
    return false;
  }

  delay(100);
  digitalWrite(18, HIGH);
  delay(200);

  // Keep the original OV7725 pin mapping and single DRAM frame buffer.
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;

  config.pin_d0 = 4;
  config.pin_d1 = 5;
  config.pin_d2 = 6;
  config.pin_d3 = 7;
  config.pin_d4 = 8;
  config.pin_d5 = 9;
  config.pin_d6 = 10;
  config.pin_d7 = 11;

  config.pin_pclk = 12;
  config.pin_vsync = 13;
  config.pin_href = 14;
  config.pin_sccb_sda = 16;
  config.pin_sccb_scl = 17;

  config.pin_xclk = -1;
  config.pin_reset = -1;
  config.pin_pwdn = -1;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = activePhotoSize;
  config.fb_count = 1;
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  Serial.println("Initializing OV7725...");
  Serial.println(activePhotoSize == FRAMESIZE_QVGA ? "Target image: QVGA 320 x 240" :
                 activePhotoSize == FRAMESIZE_HQVGA ? "Target image: HQVGA 240 x 176" : "Target image: configured resolution");
  logDmaHeap();
  Serial.printf("Free heap before camera: %u, largest: %u bytes\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    logDmaHeap();
    powerDownCamera();
    return false;
  }

  cameraReady = true;
  Serial.println("Camera initialized!");
  return true;
}

// Free the actual driver allocations, not just the frame buffer reference.
bool releaseCamera() {
  if (!cameraReady) return true;

  esp_err_t err = esp_camera_deinit();
  cameraReady = false;
  powerDownCamera();
  if (err != ESP_OK) {
    Serial.printf("Camera deinit failed: 0x%x\n", err);
    return false;
  }
  Serial.println("Camera resources released.");
  Serial.printf("Heap after camera release: %u bytes, largest: %u bytes\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  return true;
}

// Record disconnect reasons without accessing camera or networking from the event task.
void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    lastWiFiDisconnectReason = info.wifi_sta_disconnected.reason;
  }
}

// Connect at boot and keep the hotspot association between visitor events.
void startWiFi() {
  wifiAnnounced = false;
  lastWiFiDisconnectReason = 0;
  lastWiFiLogAt = millis();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);
  Serial.printf("Connecting WiFi: %s\n", ssid);
}

// Poll Wi-Fi status and SNTP even when there is no visitor event.
void serviceWiFi() {
  if (WiFi.getMode() == WIFI_OFF) return;

  if (WiFi.status() != WL_CONNECTED) {
    wifiAnnounced = false;
    if (millis() - lastWiFiLogAt >= 5000UL) {
      lastWiFiLogAt = millis();
      Serial.printf("WiFi waiting: status=%d, disconnect reason=%u\n",
                    (int)WiFi.status(), (unsigned)lastWiFiDisconnectReason);
    }
    return;
  }

  if (!wifiAnnounced) {
    wifiAnnounced = true;
    Serial.println("WiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    Serial.printf("WiFi RSSI: %d dBm\n", (int)WiFi.RSSI());
  }

  if (!clockRequested ||
      (time(nullptr) < MIN_VALID_TIME &&
       millis() - lastNtpRequestAt >= 20000UL)) {
    configTime(0, 0, "time.google.com", "pool.ntp.org");
    clockRequested = true;
    lastNtpRequestAt = millis();
    Serial.println("Synchronizing clock for Discord HTTPS...");
  }

  if (!clockAnnounced && time(nullptr) >= MIN_VALID_TIME) {
    clockAnnounced = true;
    Serial.println("Clock synchronized.");
  }
}

// Try HQVGA only after QVGA fails with the radio already off.
// Retain the fallback for the rest of this boot to avoid repeated failed init.
bool tryCameraFallback() {
  if (!ALLOW_HQVGA_FALLBACK || activePhotoSize != FRAMESIZE_QVGA) return false;

  Serial.println("QVGA reinit failed; switching to HQVGA 240 x 176.");
  activePhotoSize = FRAMESIZE_HQVGA;
  return initializeCamera();
}

// Keep Wi-Fi connected when possible. Release all JPEG output memory before
// asking the camera driver for another large contiguous DMA allocation.
bool ensureCameraReady() {
  if (cameraReady) return true;
  freeJpegBuffer();
  if (initializeCamera()) return true;

  if (WiFi.getMode() == WIFI_OFF) {
    return tryCameraFallback();
  }

  Serial.println("Camera restart failed with WiFi on. Trying WiFi-off recovery...");
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  delay(300);

  bool ready = initializeCamera();
  if (!ready) ready = tryCameraFallback();

  startWiFi();
  if (ready) {
    Serial.println("Camera restored; WiFi reconnecting.");
  }
  return ready;
}

void queueDiscordPhoto(uint32_t eventNumber) {
  discordEvent = eventNumber;
  discordQueuedAt = millis();
  discordPending = true;
  discordStatus = "Notification pending";
}

// TLS has closed. Actually free the JPEG allocation before camera restart.
void finishDiscordEvent() {
  discordPending = false;
  freeJpegBuffer();
  Serial.println("JPEG memory freed before camera restart.");
  logDmaHeap();

  Serial.println("Reinitializing camera (keep WiFi connected)...");
  Serial.printf("Heap before camera restart: %u bytes, largest: %u bytes\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  if (ensureCameraReady()) {
    Serial.println("Camera ready for next visitor.");
  } else {
    Serial.println("Camera restart failed; will retry on next motion.");
  }
}

// Wait for Wi-Fi and a valid clock before opening verified HTTPS.
void processDiscord() {
  if (!discordPending) return;

  if (!validWebhookURL(discordWebhook)) {
    discordStatus = "Configure webhook URL";
    Serial.println(discordStatus);
    finishDiscordEvent();
    return;
  }

  if (millis() - discordQueuedAt >= DISCORD_QUEUE_TIMEOUT_MS) {
    if (WiFi.status() != WL_CONNECTED) {
      discordStatus = "WiFi connection timeout";
      Serial.printf("WiFi status=%d, disconnect reason=%u\n",
                    (int)WiFi.status(), (unsigned)lastWiFiDisconnectReason);
    } else {
      discordStatus = "NTP time sync timeout";
    }
    Serial.println(discordStatus);
    finishDiscordEvent();
    return;
  }

  if (WiFi.status() != WL_CONNECTED || time(nullptr) < MIN_VALID_TIME) return;

  // The camera driver is released; the JPEG remains available until sending ends.
  sendDiscordPhoto(discordEvent);
  finishDiscordEvent();
}

// Trigger once per HIGH period only after the signal stays HIGH long enough.
void updatePir() {
  bool current = digitalRead(PIR_PIN) == HIGH;
  unsigned long now = millis();

  if (!pirReady) {
    if (now - pirStartMs < PIR_WARMUP_MS) return;
    pirReady = true;
    lastPirState = current;
    pirHighTiming = false;
    Serial.println("PIR ready!");
    if (current) Serial.println("Waiting for PIR output to return LOW.");
    return;
  }

  bool risingEdge = current && !lastPirState;
  bool fallingEdge = !current && lastPirState;
  lastPirState = current;

  // A LOW signal cancels any unconfirmed HIGH interval and rearms detection.
  if (!current) {
    if (fallingEdge) {
      if (pirHighTiming) {
        Serial.printf("PIR HIGH ended after %lu ms; short event ignored.\n",
                      now - pirHighStartMs);
      } else {
        Serial.println("No motion. Ready for next event.");
      }
    }
    pirHighTiming = false;
    return;
  }

  // Start a new non-blocking timer on a rising edge when no upload is pending.
  if (risingEdge) {
    if (discordPending) {
      pirHighTiming = false;
      Serial.println("Motion during upload; skipped.");
      return;
    }

    pirHighStartMs = now;
    pirHighTiming = true;
    Serial.printf("PIR HIGH; confirming for %lu ms...\n", PIR_HOLD_MS);
  }

  // Do not capture while LOW, during an upload, or after this HIGH was handled.
  if (!pirHighTiming || discordPending) return;
  if (now - pirHighStartMs < PIR_HOLD_MS) return;

  // Consume the HIGH interval before capture so the same signal cannot retrigger.
  pirHighTiming = false;
  ++motionCount;
  Serial.printf("PIR HIGH confirmed for %lu ms. Event #%lu\n",
                now - pirHighStartMs, (unsigned long)motionCount);

  if (!ensureCameraReady() || !capturePhoto()) {
    Serial.println("No notification: camera capture failed");
    return;
  }

  // Compression completes before camera memory is released.
  if (!releaseCamera()) {
    freeJpegBuffer();
    Serial.println("No notification: unable to release camera");
    return;
  }

  queueDiscordPhoto(motionCount);
  if (WiFi.getMode() == WIFI_OFF) startWiFi();
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(PIR_PIN, INPUT);
  pirStartMs = millis();
  Serial.println("PIR warming up (60 seconds)...");
  Serial.printf("PIR continuous HIGH threshold: %lu ms\n", PIR_HOLD_MS);

#if CONFIG_OV7725_SUPPORT
  Serial.println("OV7725 driver support: Enabled");
#else
  Serial.println("OV7725 driver support: Disabled or undefined");
#endif

  WiFi.onEvent(onWiFiEvent);
  WiFi.mode(WIFI_OFF);
  if (!ensureCameraReady()) {
    Serial.println("Camera not ready; will retry on next motion.");
  }

  startWiFi();
  Serial.println("Low-memory mode: waiting for PIR motion (WiFi stays on).");
}

void loop() {
  serviceWiFi();
  updatePir();
  processDiscord();
  delay(10);
}
