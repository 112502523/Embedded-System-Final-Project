# Smart Visitor Alert System（智慧訪客警示系統）

本專案使用 **ESP32-S3-WROOM-1、OV7725 相機與 HC-SR501 PIR 感測器**，實作事件驅動式訪客警示系統。當 PIR 輸出持續為 HIGH 達設定時間，ESP32-S3 擷取現場照片、將 RGB565 影像轉為 JPEG，並透過 HTTPS Discord Webhook 將通知與照片傳送至指定頻道。

本版本取消早期的網頁監看功能，專注於動作偵測、低記憶體影像處理與即時通知。

## 1. Features（功能）

- PIR 暖機 60 秒，避免啟動期間誤觸發。
- 預設持續 HIGH 4 秒才確認事件；短暫 HIGH 不觸發。
- 同一次 HIGH 期間僅觸發一次，回到 LOW 後才接受下一次事件。
- 彩色 QVGA（320 × 240）拍攝；記憶體不足時可備援為 HQVGA（240 × 176）。
- RGB565 軟體 JPEG 編碼，支援依輸出緩衝區容量降低 JPEG 品質。
- 分階段配置與釋放相機、JPEG 和 TLS 所需記憶體。
- 使用 HTTPS、CA 憑證驗證及 NTP 時間同步傳送 Discord 通知。
- 序列監控器可查看 PIR 狀態、Heap、DMA、Wi-Fi 與傳送結果。

## 2. System Architecture（系統架構）

```mermaid
flowchart TD
    A[啟動並初始化相機、Wi-Fi] --> B[PIR 暖機 60 秒]
    B --> C[等待 LOW 到 HIGH]
    C --> D{持續 HIGH 達 4 秒?}
    D -- 未達門檻且回到 LOW --> C
    D -- 達到門檻 --> E[擷取影像並編碼 JPEG]
    E --> F[釋放相機與 DMA 資源]
    F --> G{Wi-Fi 及時間同步可用?}
    G -- 是 --> H[HTTPS 傳送 Discord 訊息與照片]
    G -- 等待超時 --> I[記錄失敗]
    H --> J[釋放 JPEG 並重新初始化相機]
    I --> J
    J --> K[回到 LOW 後等待新事件]
    K --> C
```

> 流程圖呈現主流程；實際程式另有初始化失敗、影像編碼失敗與上傳錯誤處理。Wi-Fi 與 NTP 狀態也會在待命時持續檢查。

## 3. Hardware Requirements（硬體需求）

| 元件 | 數量 | 用途 |
|---|---:|---|
| ESP32-S3-WROOM-1 開發板 | 1 | 主控、影像處理、Wi-Fi |
| OV7725 相機模組 | 1 | 擷取 RGB565 彩色影像 |
| HC-SR501 PIR 感測器 | 1 | 感測移動造成的紅外線變化 |
| 杜邦線 | 若干 | 連接相機與 PIR |
| USB 資料傳輸線 | 1 | 燒錄程式、供電與除錯 |
| 2.4 GHz Wi-Fi 網路 | 1 | 連線至 Discord |

### Camera Pin Assignment（相機接腳）

以下 GPIO 對照來自 `initializeCamera()` 的 `camera_config_t` 與手動時脈控制設定：

| OV7725 訊號／驅動資料位元 | ESP32-S3 |
|---|---|
| 3V3 | 3.3 V |
| GND | GND |
| SCCB SDA / SIOD | GPIO 16 |
| SCCB SCL / SIOC | GPIO 17 |
| VSYNC | GPIO 13 |
| HREF | GPIO 14 |
| PCLK | GPIO 12 |
| XCLK | GPIO 15 |
| Camera logical d0 | GPIO 4 |
| Camera logical d1 | GPIO 5 |
| Camera logical d2 | GPIO 6 |
| Camera logical d3 | GPIO 7 |
| Camera logical d4 | GPIO 8 |
| Camera logical d5 | GPIO 9 |
| Camera logical d6 | GPIO 10 |
| Camera logical d7 | GPIO 11 |
| RESET | GPIO 18 |
| PWDN | GPIO 21 |

`d0` 至 `d7` 為相機驅動程式的 8 位元邏輯資料線，並非一定等同於模組絲印 D0 至 D7。原相機板標有 D0 至 D9；實體資料腳對應順序請依模組規格與原本已成功拍攝的接線確認。

### PIR Pin Assignment（PIR 接腳）

| HC-SR501 | ESP32-S3 |
|---|---|
| VCC | 依模組額定供電規格（常見版本使用 5 V） |
| OUT | GPIO 2 |
| GND | GND |

**接線注意：** 先斷電再接線，所有模組共地；確認 PIR OUT 為 ESP32-S3 可接受的 3.3 V 邏輯，勿將 5 V 訊號直接接入 GPIO。相機 3V3 腳不可接 5 V。

## 4. Software Requirements（軟體需求）

- Arduino IDE
- Espressif Arduino-ESP32 board package（須包含已編譯且啟用 OV7725 支援的相機驅動）
- Discord 帳號與可管理 Webhook 的文字頻道
- 程式使用的函式庫／標頭：
  - `Arduino.h`
  - `esp_camera.h`、`img_converters.h`
  - `driver/ledc.h`、`esp_heap_caps.h`
  - `WiFi.h`、`WiFiClientSecure.h`、`time.h`

上述 ESP32 相關函式庫通常包含於相容的 Arduino-ESP32 開發環境。不要任意混用不相容的相機驅動版本。

## 5. Installation and Setup（安裝與設定）

1. 安裝 [Arduino IDE](https://www.arduino.cc/en/software)。
2. 於 Preferences 的 Additional Boards Manager URLs 加入：

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

3. 在 Boards Manager 安裝 `esp32 by Espressif Systems`。
4. 選擇與實際開發板相符的 ESP32-S3 板型；通用板可先選 `ESP32S3 Dev Module`，依模組規格設定 Flash 與 PSRAM。本程式相機 framebuffer 明確使用 DRAM，不依賴 PSRAM。
5. 使用 USB 資料線連接開發板的 UART 埠，選擇正確的 COM Port。若 CP2102N 未被 Windows 辨識，可先安裝 [Silicon Labs CP210x VCP 驅動程式](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)。
6. 開啟 `VisitorAlert_Discord_PIR_Hold/VisitorAlert_Discord_PIR_Hold.ino`。Arduino sketch 資料夾與主 `.ino` 檔名應相同；若下載後檔名含 `(1)`，請整理為相同名稱。
7. 設定 Wi-Fi 與 Discord Webhook（見下節），編譯並上傳。
8. 開啟 Serial Monitor，Baud Rate 設為 `115200`，等待 PIR 完成暖機及 Wi-Fi/NTP 初始化。

Arduino-ESP32 套件的實際版本及板型選項應以原本已成功燒錄的環境為準；本專案未保存可重現的完整工具鏈版本清單。

## 6. Configuration（參數設定）

### Wi-Fi 與 Discord Webhook

在 Discord 的伺服器設定 → 整合（Integrations）→ Webhooks 建立 Webhook，指定通知頻道並複製 URL。將程式開頭的設定替換為自己的資料：

```cpp
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
const char* discordWebhook = "YOUR_DISCORD_WEBHOOK_URL";
```

> 不要把實際密碼或 Webhook URL 提交至 GitHub、公用報告或截圖。若 Webhook 外洩，應刪除或重新建立。接收頻道請限制在有權查看照片的使用者。

### Detection and Camera Settings（感測與相機設定）

| 參數 | 預設值 | 說明 |
|---|---|---|
| `PIR_PIN` | `2` | PIR OUT 接腳 |
| `PIR_WARMUP_MS` | `60000UL` | PIR 暖機時間，毫秒 |
| `PIR_HOLD_MS` | `4000UL` | 持續 HIGH 的確認時間（4 秒） |
| `PHOTO_SIZE` | `FRAMESIZE_QVGA` | 320 × 240 |
| `ALLOW_HQVGA_FALLBACK` | `true` | QVGA 無法初始化時允許降至 240 × 176 |
| `JPEG_BUFFER_BYTES` | `16 * 1024` | JPEG 輸出優先配置容量 |
| `DISCORD_QUEUE_TIMEOUT_MS` | `45000UL` | 等待網路及有效時間的上限，毫秒 |

例如將感測門檻改為 3 秒：

```cpp
// Require continuous HIGH for 3 seconds.
constexpr unsigned long PIR_HOLD_MS = 3000UL;
```

PIR 模組的延遲與重複觸發模式會影響 HIGH 持續時間。程式判斷的是感測器訊號，而非精確的人員停留時間。

## 7. Program Structure（核心函式）

| 函式 | 功能 |
|---|---|
| `setup()` | 初始化序列埠、PIR、相機與 Wi-Fi |
| `loop()` | 持續執行網路維護、PIR 偵測與 Discord 待送處理 |
| `updatePir()` | 檢查暖機、訊號上升緣、持續 HIGH 及事件重新武裝 |
| `initializeCamera()` | 設定 20 MHz XCLK、SCCB、RGB565 與 framebuffer |
| `capturePhoto()` | 取得較新的影像並轉為 JPEG |
| `allocateJpegBuffer()` | 嘗試配置 16、12 或 8 KiB JPEG 輸出空間 |
| `saveJpegChunk()` / `encodeFrame()` | 逐段寫入 JPEG，避免溢位並檢查檔案標記 |
| `releaseCamera()` | 解除相機驅動配置、停止 XCLK 及控制 PWDN |
| `startWiFi()` / `serviceWiFi()` | Wi-Fi 連線、斷線記錄及 NTP 時間同步 |
| `processDiscord()` | 等待傳送條件，處理事件與逾時 |
| `sendDiscordPhoto()` | 透過 HTTPS multipart/form-data 傳送文字與影像 |
| `finishDiscordEvent()` / `ensureCameraReady()` | 釋放 JPEG、重新初始化相機並進行必要的降解析度復原 |

### Memory Optimization（記憶體最佳化）

QVGA 的 RGB565 原始資料大小為：

```text
320 × 240 × 2 = 153,600 bytes (150 KiB)
```

OV7725 不直接輸出 JPEG，因此使用 `frame2jpg_cb()` 轉換；JPEG 超過緩衝區時，依序嘗試 60、45、30、20 的編碼品質。編碼後先釋放相機資源，再進行 TLS 網路傳送，最後釋放 JPEG 並復原相機，以降低高峰記憶體需求。

## 8. Usage and Test Results（操作與測試）

1. 啟動開發板並等待 PIR 暖機 60 秒。
2. 確認序列監控器顯示相機初始化、Wi-Fi 及時間同步成功。
3. 在 PIR 感測範圍內移動，使輸出持續為 HIGH 達設定門檻。
4. 打開 Discord 指定頻道，查看事件訊息及 `visitor.jpg`。
5. 等待 PIR 回到 LOW 後，再測試下一次事件。

預期正常流程的序列輸出（示意）：

```text
Camera initialized!
WiFi connected!
Clock synchronized.
PIR ready!
PIR HIGH; confirming for 4000 ms...
PIR HIGH confirmed for 4000 ms. Event #1
Captured: 320 x 240, RGB565 bytes: 153600
Visitor photo saved: ... bytes, quality 60
Camera resources released.
Discord photo sent successfully!
Camera ready for next visitor.
```

已知開發測試中成功收到 Discord 彩色照片；QVGA 影像曾以品質 60 壓縮至 6,605 及 6,919 bytes。這些是不同測試事件的量測值，影像內容不同會影響大小，並非固定輸出容量或完整可靠度測試。

## 9. Troubleshooting（問題排除）

| 錯誤／現象 | 排除方式 |
|---|---|
| `ESP_ERR_NOT_SUPPORTED (0x106)` | 檢查程式是否使用 RGB565、相機驅動是否編譯了 OV7725 支援、SCCB/PID 與 XCLK 是否正常。單改 sketch 的巨集不足以啟用預編譯驅動。 |
| `JPG buffer malloc failed` | 檢查 free heap 與 largest free block，先使用較小影像、單一 framebuffer、callback JPEG 編碼與有限容量配置。 |
| `DMA buffer ... malloc failed` | 檢查最大連續 DMA 區塊，確認 JPEG 已釋放，再重新配置相機；必要時使用 HQVGA。 |
| `HTTPS connection failed` | 檢查 Wi-Fi、NTP、CA 憑證、Webhook URL 及 TLS 前剩餘記憶體。 |
| `WiFi waiting: status=6` | 代表尚未連線；檢查熱點是否開啟、SSID 與密碼，以及 2.4 GHz 相容性。若使用 iPhone，可開啟最大化相容性並停留在個人熱點畫面，確認能重新連線。 |
| `PIR HIGH ended after 10 ms` | 優先檢查杜邦線與接頭是否接觸不良，再適當調整 PIR 延遲和靈敏度。實作中曾以更換杜邦線解決此異常。 |
| Discord HTTP 401、403、404 | 檢查 Webhook 是否有效及頻道權限。 |
| Discord HTTP 429 | 受到 Discord 速率限制，避免連續快速重新傳送。 |

## 10. Known Limitations and Future Work（限制與未來改進）

- 目前事件暫存僅保留一張待送影像；傳送或相機復原時可能略過新事件。
- Wi-Fi 或 NTP 等待超時後會丟棄照片，尚無持久化離線佇列。
- 目前程式依靠 Arduino-ESP32 自動重連，曾觀察到 `status=6, reason=74` 未恢復；具體原因尚未確認，可進一步加入間隔重連或退避策略。
- PIR 並非身分、人臉或精確停留時間辨識器。
- 仍需進行長時間穩定度測試，量測通知成功率、端到端延遲及記憶體變化。
- 僅在已獲同意的環境部署相機，並保護擷取影像、網路憑據與通知頻道。

## 11. References（參考資料）

- [Espressif Arduino-ESP32 Installation Guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)
- [Espressif ESP32 Camera Driver](https://github.com/espressif/esp32-camera)
- [Arduino-ESP32 Wi-Fi API](https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/wifi.html)
- [Discord Webhook Documentation](https://docs.discord.com/developers/resources/webhook)

---

本文件以工作區的 `VisitorAlert_Discord_PIR_Hold.ino` 版本為準。若實際燒錄程式已修改接腳、感測門檻或重連機制，請同步更新本文件。
