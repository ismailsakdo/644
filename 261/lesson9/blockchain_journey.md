## PROJECT STATE

| Field | Value |
| --- | --- |
| **CURRENT JOURNEY** | Lesson 9 — Embedded Blockchain Mechanics & ThingSpeak IoT Ledger for MBA Students |
| **CURRENT OBJECTIVE** | Deliver an integrated, implementation-ready hardware/software architecture, complete PlatformIO firmware, independent Python auditor, and MBA classroom lab guide for a walking-validated blockchain pedometer on M5Stack Stick S3. |
| **KNOWN HARDWARE** | **USER-PROVIDED FACT:** Primary target is M5Stack Stick S3 (`ESP32-S3-PICO-1-N8R8`, 8 MB Flash, OPI PSRAM) with onboard IMU and user buttons. Fallback target is M5StickC / M5StickC Plus (`ESP32`). |
| **KNOWN SOFTWARE** | **USER-PROVIDED FACT:** PlatformIO (`espressif32`, Arduino framework), `m5stack/M5Unified`, `m5stack/M5GFX`. Built-in ESP32 core libraries: `WiFi.h`, `HTTPClient.h`, `mbedtls/md.h`. |
| **CONFIRMED INTERFACES** | USB CDC Serial (`115200` baud), ThingSpeak HTTP REST Update API (`POST [http://api.thingspeak.com/update](http://api.thingspeak.com/update)`), `M5Unified` HAL for IMU, buttons, and display. |
| **KNOWN UNKNOWNS** | 1. Exact IMU silicon model, I2C bus pins, and display pixel dimensions on M5Stack Stick S3 (`UNKNOWN — REQUIRES VERIFICATION` — abstracted via `M5Unified` HAL).<br>

<br>2. Wi-Fi SSID/password and ThingSpeak Channel Write/Read API Keys (`UNKNOWN — REQUIRES VERIFICATION` — user-supplied in `include/config.h`).<br>

<br>3. ThingSpeak account tier rate limit (`ASSUMPTION`: Free tier = 15 s minimum interval).<br>

<br>4. Exact pedometer dynamic acceleration threshold for chosen body-mount position (`ASSUMPTION`: initial defaults provided; requires bench calibration). |
| **DEPENDENCIES** | PlatformIO Core, `m5stack/M5Unified`, `m5stack/M5GFX`, active ThingSpeak channel with Fields 1–8 enabled, Python 3.8+ (standard library only) for classroom audit script. |
| **DO NOT IMPLEMENT YET** | Stage 2: NVS/LittleFS flash persistence across reboots, HTTPS TLS root CA pinning, NTP wall-clock sync, multi-node P2P consensus (ESP-NOW), or TinyML gait classification. |

---

## 1. MBA Curriculum Framing: Why Embedded IoT Needs Blockchain

Before writing firmware, MBA students must understand the **business problem** this hardware solves. Standard IoT deployments suffer from the **Mutable Database Problem**: a central administrator (or compromised employee) can silently alter historical sensor logs in a spreadsheet or cloud database.

| Embedded Mechanism (M5Stack Stick S3) | Blockchain Concept | MBA Business Application |
| --- | --- | --- |
| **IMU Cadence Filter (Raw vs. Confirmed Steps)** | **Data Validation / Oracle Quality** | Prevents garbage-in/garbage-out (e.g., shaking a tracker on a desk to earn corporate wellness insurance discounts). |
| **SHA-256 Block Hash** | **Cryptographic Fingerprint** | Guarantees any 1-step post-hoc edit changes the entire 64-character hex digest. |
| **`prevHash` Pointer** | **Immutable Chain Linkage** | Modifying Block 1 invalidates Blocks 2, 3, ..., N simultaneously—making silent historical fraud mathematically detectable. |
| **Nonce & Leading Zeros (`00...`)** | **Proof-of-Work (PoW)** | Introduces deliberate computational friction so rewriting history requires measurable time/energy cost. |
| **ThingSpeak Cloud Recorder** | **External Audit Witness / Off-Chain Anchor** | Embedded RAM is small and local; anchoring block hashes to an external timestamped recorder prevents a rogue device from quietly replacing its own history. |
| **Button B Tamper Attack** | **Audit Failure / Insider Fraud Simulation** | Demonstrates live in class why cryptographic auditing detects insider manipulation in seconds without trusting the hardware operator. |

**Key Business Limitation to Teach (The Oracle Problem):**
Blockchain guarantees **data integrity after block sealing**, NOT physical truth before measurement. If an employee straps the M5Stack Stick S3 to a dog or a paint shaker that mimics human walking cadence (1–2 Hz), the blockchain will faithfully immobilize fake walking data. This is why Stage 1 pairs **edge DSP validation** (cadence filtering) with **cryptographic chaining**.

---

## 2. Hardware-First Engineering Architecture

### 2.1 Bottom-Up System Stack

```text
HARDWARE             M5Stack Stick S3 (ESP32-S3-PICO-1-N8R8) | Fallback: M5StickC Plus
  ↓                  Onboard 6-axis IMU, Display, Button A, Button B, 2.4 GHz Wi-Fi
ELECTRICAL INTERFACE Internal I2C (IMU), SPI (LCD), GPIO (Buttons) — Pinout: UNKNOWN — REQUIRES VERIFICATION
  ↓                  (Delegated to M5Unified board auto-detection; zero hardcoded GPIOs)
PROTOCOL             I2C sensor read, SPI display write, USB-CDC 115200 bps, HTTP/1.1 POST
  ↓
DRIVER               M5Unified (M5.Imu, M5.BtnA, M5.BtnB) + M5GFX (M5.Display) + WiFi/HTTPClient + mbedtls_md
  ↓
PARSER / DSP         50 Hz IMU sampler -> 3-axis magnitude -> IIR gravity estimator ->
  ↓                  Hysteresis peak detector -> 4-step rhythmic cadence gate (Walking vs. Noise)
DATA MODEL           Fixed-size Block struct (index, timestampSec, batchSteps, cumulativeSteps,
  ↓                  rejectedSpikes, nonce, prevHash[65], hash[65], syncedToCloud)
APPLICATION LOGIC    SHA-256 Proof-of-Work miner, full-chain verifier, Button B fraud injector
  ↓
DISPLAY / UI         4 Hz non-blocking status renderer (Steps, Chain Height, Hash Prefix, Audit Banner)
  ↓
STORAGE              Deterministic fixed-capacity RAM Ledger (MAX_BLOCKS = 64; zero heap churn)
  ↓
NETWORK / CLOUD      Non-blocking rate-limited (15 s) ThingSpeak FIFO uploader + Offline Queue
  ↓
AI / ML              [DO NOT IMPLEMENT YET — Stage 2 TinyML gait classifier placeholder]
  ↓
FEEDBACK             Visual GREEN/RED audit screen + Serial CSV/diagnostic trace + Python Audit Verifier

```

### 2.2 Requirements, Constraints, Facts, Assumptions & Unknowns

| Category | Item | Classification / Engineering Impact |
| --- | --- | --- |
| **Hardware Env** | Primary: `m5stack-s3` (`esp32-s3-devkitc-1`, `default_8MB.csv`, `qio_opi`). Fallback: `m5stick-plus` (`m5stick-c`). | **USER-PROVIDED FACT** |
| **IMU Pins / Chip** | Exact IMU model and I2C SDA/SCL GPIOs on Stick S3. | **UNKNOWN — REQUIRES VERIFICATION** — Mitigated by using `M5.Imu` HAL exclusively. |
| **Screen Size** | Exact pixel resolution and default rotation of Stick S3 LCD. | **UNKNOWN — REQUIRES VERIFICATION** — Mitigated by conservative top-left layout using `M5.Display.width()` and `height()`. |
| **Crypto API** | `mbedtls/md.h` (`MBEDTLS_MD_SHA256`) used instead of `mbedtls_sha256_*_ret`. | **ENGINEERING DECISION** — Compiles cleanly on both ESP-IDF 4.x (mbedTLS 2.x) and ESP-IDF 5.x (mbedTLS 3.x) without `_ret` deprecation breaks. |
| **Pedometer DSP** | 50 Hz sampling, gravity IIR $\alpha = 0.90$, peak high `0.28 g`, low `0.10 g`, cadence `280–1400 ms`, `4` consecutive steps required to confirm walking. | **ASSUMPTION** — Empirically reasonable for handheld/pocket walking; calibrate in `include/config.h` during bench test. |
| **PoW Difficulty** | `2` leading hex zeros (`"00"`, ~256 hashes avg, less than 30 ms on ESP32-S3). | **ASSUMPTION** — Fast enough to avoid blocking pedometer/WDT while visually demonstrating nonce work. |
| **ThingSpeak Rate** | 15,000 ms minimum interval between POST requests; max 255 chars per field. | **ASSUMPTION** — Standard ThingSpeak free-tier limit; verify if using paid license. |
| **Transport Security** | Plaintext `[http://api.thingspeak.com/update](http://api.thingspeak.com/update)` for Stage 1 classroom reliability. | **KNOWN TRADE-OFF** — Avoids TLS root CA certificate drift in class; API key is exposed in transit on open Wi-Fi. Do not use HTTP in production. |

### 2.3 Canonical Block Data Model & Hash Preimage

To allow MBA students to **independently verify** the hardware's hashes from a ThingSpeak CSV export, every single field hashed by the M5Stack Stick S3 is transmitted verbatim to ThingSpeak.

**Canonical Preimage String (ASCII, pipe-delimited, no trailing newline):**

```text
<index>|<timestampSec>|<batchSteps>|<cumulativeSteps>|<rejectedSpikes>|<prevHash>|<nonce>

```

**ThingSpeak Channel Field Mapping (Enable Fields 1–8 + Show Status):**

| ThingSpeak Field | Block Struct Member | Type | Purpose in MBA Audit & Dashboard |
| --- | --- | --- | --- |
| `field1` | `index` | `uint32_t` | Block height (`0` = Genesis, `1..63` = Mined batches) |
| `field2` | `batchSteps` | `uint32_t` | Corrected walking steps sealed in this block (chartable) |
| `field3` | `cumulativeSteps` | `uint32_t` | Total verified walking steps to date (chartable) |
| `field4` | `rejectedSpikes` | `uint32_t` | Non-walking impulses filtered out by cadence gate (chartable) |
| `field5` | `nonce` | `uint32_t` | Proof-of-Work iterations required to satisfy `"00..."` |
| `field6` | `timestampSec` | `uint32_t` | Deterministic device uptime seconds at block creation |
| `field7` | `prevHash` | `char[65]` | Full 64-char SHA-256 hex of previous block (`64 x '0'` for Genesis) |
| `field8` | `hash` | `char[65]` | Full 64-char SHA-256 hex of current block |
| `status` | Audit string | `char[]` | Human-readable tag (e.g., `VALID_BLK_3`) |

> **ThingSpeak Dashboard Note:** Fields 1–6 plot directly as numeric time-series charts. Fields 7 and 8 store 64-character hex strings; ThingSpeak's default numeric plot ignores hex strings, but the full strings are preserved in the JSON/CSV feed export for mathematical verification.

### 2.4 System Finite State Machine (FSM)

```text
                       ┌──────────────────┐
                       │   STATE_INIT     │
                       │ (HAL, IMU, Gen0) │
                       └────────┬─────────┘
                                │ Genesis mined
                                ▼
        ┌───────────────────────────────────────────────┐
        │                STATE_COLLECTING               │◄──────────────┐
        │  50 Hz IMU DSP | Cadence Filter | Async WiFi  │               │
        │  & 15s ThingSpeak FIFO Uploader               │               │
        └──────┬───────────────────┬────────────────────┘               │
               │ BtnA Short Press  │ BtnB Short Press                   │
               │ (or Auto-Seal)    │ (Fraud Simulation)                 │
               ▼                   ▼                                    │
    ┌──────────────────┐  ┌────────────────────────┐                    │
    │   STATE_MINING   │  │   STATE_TAMPER_ALERT   │                    │
    │ SHA-256 PoW Loop │  │ Corrupts Blk #1 (+5000)│                    │
    │ (WDT-safe yield) │  │ verifyChain() -> FAIL  │                    │
    └────────┬─────────┘  │ RED Screen Locked      │                    │
             │ Mined &    └───────────┬────────────┘                    │
             │ Verified               │ BtnB Long Press (>1.5s)         │
             └────────────────────────┼─────────────────────────────────┘
                                      ▼
                            (Reset Ledger to Genesis)

```

| State | Entry Action | Active Behavior | Exit Trigger |
| --- | --- | --- | --- |
| `STATE_INIT` | Init `M5Unified`, verify IMU, connect Wi-Fi (non-blocking), mine Genesis Block (`index = 0`). | Transition immediately once Genesis is ready. | Genesis valid -> `STATE_COLLECTING`. |
| `STATE_COLLECTING` | Draw GREEN/CYAN live dashboard. | Sample IMU at 50 Hz; validate walking cadence; upload unsynced blocks to ThingSpeak every 15 s. | BtnA Click -> `STATE_MINING`; BtnA Hold -> Audit Toast; BtnB Click -> `STATE_TAMPER_ALERT`; BtnB Hold -> Reset Ledger. |
| `STATE_MINING` | Snapshot `unsealedBatchSteps` and `unsealedRejectedSpikes`. | Run SHA-256 PoW with `yield()` every 64 hashes; append block; run `verifyChain()`. | Valid block appended -> `STATE_COLLECTING`; Ledger full/error -> Display warning & return. |
| `STATE_TAMPER_ALERT` | Mutate `chain[1].batchSteps += 5000` (if chain height greater than 1) without re-mining; run `verifyChain()`. | Lock RED fraud alarm showing broken block index and mismatch reason; halt new mining. | BtnB Hold (greater than 1.5 s) -> Reset Ledger & return to `STATE_COLLECTING`. |

### 2.5 Project File Structure

```text
lesson09_blockchain_pedometer/
├── platformio.ini                  # Build environments (m5stack-s3 & m5stick-plus)
├── include/
│   └── config.h                    # Wi-Fi, ThingSpeak API key, DSP & PoW constants
├── src/
│   └── main.cpp                    # Complete embedded firmware (DSP + Blockchain + ThingSpeak)
└── tools/
    └── verify_thingspeak_ledger.py # Independent MBA classroom CSV/JSON auditor

```

---

## 3. Integrated Implementation (`CODE REVIEWED — NOT COMPILED`)

### 3.1 `platformio.ini`

**Change Control vs. User-Provided Example:**

* **Preserved:** Exact `[env:m5stack-s3]` and `[env:m5stick-plus]` board definitions, partitions, OPI PSRAM settings, upload speeds, and USB CDC flags.
* **Removed:** Unused libraries (`SinricPro`, `ArduinoJson`, `WebSockets`, `WiFiManager`) and `-include include/mbedtls_hmac_shim.h` (which would cause a fatal missing-header compile error in a standalone Lesson 9 repository).

```ini
[platformio]
default_envs = m5stack-s3

[env]
framework = arduino
monitor_speed = 115200
lib_deps =
    m5stack/M5Unified
    m5stack/M5GFX

; ====================================================================
; Environment 1: M5Stack Stick S3 (ESP32-S3-PICO-1-N8R8)
; ====================================================================
[env:m5stack-s3]
platform = espressif32
board = esp32-s3-devkitc-1
upload_speed = 921600
board_build.arduino.partitions = default_8MB.csv
board_build.arduino.memory_type = qio_opi

build_flags =
    -std=gnu++17
    -DESP32S3
    -DBOARD_HAS_PSRAM
    -DARDUINO_M5STACK_STICK_S3
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DARDUINO_USB_MODE=1
    -O2

; ====================================================================
; Environment 2: M5StickC / M5StickC Plus (ESP32 Classic Fallback)
; ====================================================================
[env:m5stick-plus]
platform = espressif32
board = m5stick-c
upload_speed = 1500000

build_flags =
    -std=gnu++17
    -O2

```

---

### 3.2 `include/config.h`

```cpp
#ifndef LESSON09_CONFIG_H
#define LESSON09_CONFIG_H

#include <stdint.h>
#include <stddef.h>

// ====================================================================
// 1. NETWORK & THINGSPEAK CONFIGURATION (USER MUST FILL)
// ====================================================================
// Leave WIFI_SSID empty ("") to run purely in offline classroom mode.
static constexpr char WIFI_SSID[]          = "YOUR_WIFI_SSID";
static constexpr char WIFI_PASSWORD[]      = "YOUR_WIFI_PASSWORD";
static constexpr char THINGSPEAK_API_KEY[] = "YOUR_THINGSPEAK_WRITE_API_KEY";
static constexpr char THINGSPEAK_URL[]     = "http://api.thingspeak.com/update";

// ThingSpeak free-tier minimum interval (ms) — ASSUMPTION: verify your tier.
static constexpr uint32_t THINGSPEAK_MIN_INTERVAL_MS = 15000UL;
static constexpr uint16_t HTTP_TIMEOUT_MS            = 5000U;
static constexpr uint32_t WIFI_RETRY_INTERVAL_MS     = 10000UL;

// ====================================================================
// 2. BLOCKCHAIN CONFIGURATION
// ====================================================================
static constexpr size_t   MAX_BLOCKS           = 64U;     // Deterministic RAM bound
static constexpr uint8_t  POW_DIFFICULTY       = 2U;      // Leading hex zeros ("00")
static constexpr uint32_t MAX_NONCE_ITERATIONS = 500000UL;// WDT & runaway protection

// ====================================================================
// 3. PEDOMETER DSP & WALKING CADENCE FILTER (ASSUMPTIONS — CALIBRATE)
// ====================================================================
static constexpr uint32_t IMU_SAMPLE_INTERVAL_MS = 20UL;  // 50 Hz sampling
static constexpr float    GRAVITY_IIR_ALPHA      = 0.90f; // Tracks DC gravity vector
static constexpr float    STEP_HIGH_THRESHOLD_G  = 0.28f; // Peak entry above gravity
static constexpr float    STEP_LOW_THRESHOLD_G   = 0.10f; // Hysteresis re-arm level
static constexpr uint32_t STEP_MIN_INTERVAL_MS   = 280UL; // Max human cadence (~3.5 Hz)
static constexpr uint32_t STEP_MAX_INTERVAL_MS   = 1400UL;// Min walking cadence (~0.7 Hz)
static constexpr uint32_t WALK_CONFIRM_STEPS     = 4UL;   // Consecutive rhythmic steps required

// ====================================================================
// 4. UI & BUTTON CONFIGURATION
// ====================================================================
static constexpr uint32_t UI_REFRESH_INTERVAL_MS = 250UL; // 4 Hz display update
static constexpr uint32_t BTN_HOLD_THRESH_MS     = 1500UL;// Long-press threshold
static constexpr uint8_t  DISPLAY_ROTATION       = 1U;    // Landscape (ASSUMPTION)

#endif // LESSON09_CONFIG_H

```

---

### 3.3 `src/main.cpp`

```cpp
// ====================================================================
// Lesson 9: Embedded Blockchain Pedometer + ThingSpeak IoT Recorder
// Target:   M5Stack Stick S3 (Primary) / M5StickC Plus (Fallback)
// Status:   CODE REVIEWED — NOT COMPILED
// ====================================================================

#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <mbedtls/md.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config.h"

// ====================================================================
// DATA MODELS & TYPES
// ====================================================================
enum class SystemState : uint8_t {
    INIT = 0,
    COLLECTING,
    MINING,
    TAMPER_ALERT
};

struct Block {
    uint32_t index;
    uint32_t timestampSec;
    uint32_t batchSteps;
    uint32_t cumulativeSteps;
    uint32_t rejectedSpikes;
    uint32_t nonce;
    char     prevHash[65];
    char     hash[65];
    bool     syncedToCloud;
};

struct PedometerState {
    bool     filterInitialized;
    bool     aboveThreshold;
    bool     walkingConfirmed;
    float    gravityEstimateG;
    float    lastDynamicG;
    uint32_t pendingSteps;
    uint32_t lastPeakMs;
    uint32_t unsealedBatchSteps;
    uint32_t unsealedRejectedSpikes;
};

struct AuditResult {
    bool        valid;
    int32_t     failedIndex;
    const char* reason;
};

// ====================================================================
// STATIC MODULE STATE (ZERO DYNAMIC ALLOCATION IN RUNTIME LOOPS)
// ====================================================================
static constexpr char GENESIS_PREV_HASH[65] =
    "0000000000000000000000000000000000000000000000000000000000000000";

static SystemState    g_state = SystemState::INIT;
static Block          g_ledger[MAX_BLOCKS];
static size_t         g_chainLength      = 0U;
static size_t         g_nextUnsyncedIdx  = 0U;
static uint32_t       g_cumulativeSteps  = 0U;
static PedometerState g_pedometer        = {};
static AuditResult    g_lastAudit        = { true, -1, "OK" };

static bool     g_imuAvailable       = false;
static bool     g_wifiConfigured     = false;
static bool     g_cloudConfigured    = false;
static uint32_t g_lastImuSampleMs    = 0UL;
static uint32_t g_lastUiDrawMs       = 0UL;
static uint32_t g_lastCloudTxMs      = 0UL;
static uint32_t g_lastWifiAttemptMs  = 0UL;
static bool     g_hasAttemptedCloud  = false;
static char     g_statusBanner[48]   = "BOOTING";

// ====================================================================
// CRYPTOGRAPHIC LAYER (SHA-256 VIA MBEDTLS_MD — IDF 4.x & 5.x SAFE)
// ====================================================================
static bool computeSha256Hex(const char* input, size_t inputLen, char outHex[65]) {
    if (input == nullptr || outHex == nullptr) {
        return false;
    }

    const mbedtls_md_info_t* mdInfo = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (mdInfo == nullptr) {
        return false;
    }

    uint8_t digest[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);

    int rc = mbedtls_md_setup(&ctx, mdInfo, 0); // 0 = digest only (no HMAC)
    if (rc == 0) {
        rc = mbedtls_md_starts(&ctx);
    }
    if (rc == 0) {
        rc = mbedtls_md_update(
            &ctx,
            reinterpret_cast<const unsigned char*>(input),
            inputLen
        );
    }
    if (rc == 0) {
        rc = mbedtls_md_finish(&ctx, digest);
    }
    mbedtls_md_free(&ctx);

    if (rc != 0) {
        return false;
    }

    static const char HEX_LUT[] = "0123456789abcdef";
    for (size_t i = 0U; i < 32U; ++i) {
        outHex[i * 2U]      = HEX_LUT[(digest[i] >> 4U) & 0x0FU];
        outHex[i * 2U + 1U] = HEX_LUT[digest[i] & 0x0FU];
    }
    outHex[64] = '\0';
    return true;
}

static bool meetsDifficulty(const char hash[65], uint8_t difficulty) {
    if (difficulty > 64U) {
        return false;
    }
    for (uint8_t i = 0U; i < difficulty; ++i) {
        if (hash[i] != '0') {
            return false;
        }
    }
    return true;
}

static int formatBlockPreimage(const Block& b, char* buf, size_t bufSize) {
    return snprintf(
        buf,
        bufSize,
        "%lu|%lu|%lu|%lu|%lu|%s|%lu",
        static_cast<unsigned long>(b.index),
        static_cast<unsigned long>(b.timestampSec),
        static_cast<unsigned long>(b.batchSteps),
        static_cast<unsigned long>(b.cumulativeSteps),
        static_cast<unsigned long>(b.rejectedSpikes),
        b.prevHash,
        static_cast<unsigned long>(b.nonce)
    );
}

static bool computeBlockHash(const Block& b, char outHex[65]) {
    char preimage[256];
    int len = formatBlockPreimage(b, preimage, sizeof(preimage));
    if (len <= 0 || static_cast<size_t>(len) >= sizeof(preimage)) {
        return false;
    }
    return computeSha256Hex(preimage, static_cast<size_t>(len), outHex);
}

// ====================================================================
// BLOCKCHAIN ENGINE (MINE, VERIFY, RESET, TAMPER SIMULATION)
// ====================================================================
static bool mineBlock(Block& b, uint8_t difficulty) {
    for (uint32_t nonce = 0UL; nonce < MAX_NONCE_ITERATIONS; ++nonce) {
        b.nonce = nonce;
        if (!computeBlockHash(b, b.hash)) {
            return false;
        }
        if (meetsDifficulty(b.hash, difficulty)) {
            return true;
        }
        // Feed RTOS idle / watchdog every 64 iterations
        if ((nonce & 0x3FUL) == 0UL) {
            yield();
        }
    }
    return false;
}

static AuditResult verifyChain() {
    AuditResult res = { true, -1, "CHAIN VALID" };
    if (g_chainLength == 0U) {
        res.valid = false;
        res.failedIndex = 0;
        res.reason = "EMPTY LEDGER";
        return res;
    }

    char recomputed[65];
    for (size_t i = 0U; i < g_chainLength; ++i) {
        const Block& curr = g_ledger[i];

        if (i == 0U) {
            if (strncmp(curr.prevHash, GENESIS_PREV_HASH, 64U) != 0) {
                res.valid = false;
                res.failedIndex = 0;
                res.reason = "BAD GENESIS PREV";
                return res;
            }
        } else {
            const Block& prev = g_ledger[i - 1U];
            if (strncmp(curr.prevHash, prev.hash, 64U) != 0) {
                res.valid = false;
                res.failedIndex = static_cast<int32_t>(i);
                res.reason = "PREV HASH BROKEN";
                return res;
            }
        }

        if (!computeBlockHash(curr, recomputed)) {
            res.valid = false;
            res.failedIndex = static_cast<int32_t>(i);
            res.reason = "HASH COMPUTE ERR";
            return res;
        }

        if (strncmp(recomputed, curr.hash, 64U) != 0) {
            res.valid = false;
            res.failedIndex = static_cast<int32_t>(i);
            res.reason = "HASH MISMATCH";
            return res;
        }

        if (!meetsDifficulty(curr.hash, POW_DIFFICULTY)) {
            res.valid = false;
            res.failedIndex = static_cast<int32_t>(i);
            res.reason = "POW INVALID";
            return res;
        }
    }
    return res;
}

static void printBlockSerial(const Block& b, const char* tag) {
    Serial.printf(
        "[%s] idx=%lu ts=%lu batch=%lu cum=%lu rej=%lu nonce=%lu prev=%.12s.. hash=%.12s..\n",
        tag,
        static_cast<unsigned long>(b.index),
        static_cast<unsigned long>(b.timestampSec),
        static_cast<unsigned long>(b.batchSteps),
        static_cast<unsigned long>(b.cumulativeSteps),
        static_cast<unsigned long>(b.rejectedSpikes),
        static_cast<unsigned long>(b.nonce),
        b.prevHash,
        b.hash
    );
}

static void resetLedgerToGenesis() {
    memset(g_ledger, 0, sizeof(g_ledger));
    g_chainLength     = 0U;
    g_nextUnsyncedIdx = 0U;
    g_cumulativeSteps = 0U;

    // Reset pedometer accumulators but keep gravity filter warm
    g_pedometer.pendingSteps           = 0UL;
    g_pedometer.walkingConfirmed       = false;
    g_pedometer.unsealedBatchSteps     = 0UL;
    g_pedometer.unsealedRejectedSpikes = 0UL;

    Block& genesis = g_ledger[0];
    genesis.index           = 0UL;
    genesis.timestampSec    = millis() / 1000UL;
    genesis.batchSteps      = 0UL;
    genesis.cumulativeSteps = 0UL;
    genesis.rejectedSpikes  = 0UL;
    genesis.nonce           = 0UL;
    genesis.syncedToCloud   = false;
    strncpy(genesis.prevHash, GENESIS_PREV_HASH, sizeof(genesis.prevHash));
    genesis.prevHash[64] = '\0';

    if (mineBlock(genesis, POW_DIFFICULTY)) {
        g_chainLength = 1U;
        g_lastAudit   = verifyChain();
        g_state       = SystemState::COLLECTING;
        snprintf(g_statusBanner, sizeof(g_statusBanner), "GENESIS MINED");
        printBlockSerial(genesis, "GENESIS");
    } else {
        g_lastAudit = { false, 0, "GENESIS MINE FAIL" };
        g_state     = SystemState::TAMPER_ALERT;
        snprintf(g_statusBanner, sizeof(g_statusBanner), "GENESIS FAIL");
    }
}

static void sealAndMineNewBlock() {
    if (g_chainLength >= MAX_BLOCKS) {
        snprintf(g_statusBanner, sizeof(g_statusBanner), "LEDGER FULL (64)");
        Serial.println("[WARN] RAM Ledger full. Hold BtnB to reset.");
        return;
    }

    g_state = SystemState::MINING;
    snprintf(g_statusBanner, sizeof(g_statusBanner), "MINING BLK %u...", static_cast<unsigned>(g_chainLength));

    const uint32_t batchSteps     = g_pedometer.unsealedBatchSteps;
    const uint32_t rejectedSpikes = g_pedometer.unsealedRejectedSpikes;

    Block& next = g_ledger[g_chainLength];
    memset(&next, 0, sizeof(Block));
    next.index           = static_cast<uint32_t>(g_chainLength);
    next.timestampSec    = millis() / 1000UL;
    next.batchSteps      = batchSteps;
    next.cumulativeSteps = g_cumulativeSteps + batchSteps;
    next.rejectedSpikes  = rejectedSpikes;
    next.syncedToCloud   = false;
    strncpy(next.prevHash, g_ledger[g_chainLength - 1U].hash, sizeof(next.prevHash));
    next.prevHash[64] = '\0';

    const uint32_t t0 = millis();
    bool mined = mineBlock(next, POW_DIFFICULTY);
    const uint32_t elapsedMs = millis() - t0;

    if (mined) {
        g_chainLength++;
        g_cumulativeSteps                  = next.cumulativeSteps;
        g_pedometer.unsealedBatchSteps     = 0UL;
        g_pedometer.unsealedRejectedSpikes = 0UL;
        g_lastAudit                        = verifyChain();
        g_state = g_lastAudit.valid ? SystemState::COLLECTING : SystemState::TAMPER_ALERT;
        snprintf(
            g_statusBanner,
            sizeof(g_statusBanner),
            "MINED #%lu (%lums)",
            static_cast<unsigned long>(next.index),
            static_cast<unsigned long>(elapsedMs)
        );
        printBlockSerial(next, "MINED");
    } else {
        g_state = SystemState::COLLECTING;
        snprintf(g_statusBanner, sizeof(g_statusBanner), "MINE TIMEOUT");
        Serial.println("[ERR] Proof-of-Work exceeded MAX_NONCE_ITERATIONS");
    }
}

static void simulateFraudTamperAttack() {
    if (g_chainLength < 2U) {
        snprintf(g_statusBanner, sizeof(g_statusBanner), "MINE BLK 1 FIRST");
        Serial.println("[DEMO] Mine at least Block #1 before simulating tamper.");
        return;
    }

    // MBA Fraud Scenario: Malicious insider inflates Block #1 step count by +5000
    // without re-mining Block #1 or subsequent blocks.
    g_ledger[1].batchSteps += 5000UL;
    Serial.printf(
        "[ATTACK] Injected +5000 fake steps into Block #1 (new batchSteps=%lu)\n",
        static_cast<unsigned long>(g_ledger[1].batchSteps)
    );

    g_lastAudit = verifyChain();
    if (!g_lastAudit.valid) {
        g_state = SystemState::TAMPER_ALERT;
        snprintf(
            g_statusBanner,
            sizeof(g_statusBanner),
            "FRAUD BLK#%ld",
            static_cast<long>(g_lastAudit.failedIndex)
        );
        Serial.printf(
            "[AUDIT FAIL] Tamper caught at Block #%ld (%s)\n",
            static_cast<long>(g_lastAudit.failedIndex),
            g_lastAudit.reason
        );
    }
}

// ====================================================================
// PEDOMETER DSP ENGINE (50 Hz CADENCE-VALIDATED WALKING DETECTOR)
// ====================================================================
static void updatePedometer(uint32_t nowMs) {
    if (!g_imuAvailable) {
        return;
    }
    if (nowMs - g_lastImuSampleMs < IMU_SAMPLE_INTERVAL_MS) {
        return;
    }
    g_lastImuSampleMs = nowMs;

    if (!M5.Imu.update()) {
        return;
    }

    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    M5.Imu.getAccelData(&ax, &ay, &az);

    const float magG = sqrtf((ax * ax) + (ay * ay) + (az * az));

    if (!g_pedometer.filterInitialized) {
        g_pedometer.gravityEstimateG  = magG;
        g_pedometer.filterInitialized = true;
        return;
    }

    // 1st-order IIR low-pass filter tracks orientation-independent gravity (~1.0 g)
    g_pedometer.gravityEstimateG =
        (GRAVITY_IIR_ALPHA * g_pedometer.gravityEstimateG) +
        ((1.0f - GRAVITY_IIR_ALPHA) * magG);

    const float dynamicG = fabsf(magG - g_pedometer.gravityEstimateG);
    g_pedometer.lastDynamicG = dynamicG;

    // Expire unconfirmed isolated bumps if cadence window elapses
    if ((g_pedometer.lastPeakMs != 0UL) &&
        ((nowMs - g_pedometer.lastPeakMs) > STEP_MAX_INTERVAL_MS)) {
        if (g_pedometer.pendingSteps > 0UL) {
            g_pedometer.unsealedRejectedSpikes += g_pedometer.pendingSteps;
            g_pedometer.pendingSteps = 0UL;
        }
        g_pedometer.walkingConfirmed = false;
    }

    // Hysteresis peak detector
    if (!g_pedometer.aboveThreshold && (dynamicG >= STEP_HIGH_THRESHOLD_G)) {
        g_pedometer.aboveThreshold = true;

        const uint32_t dtMs = (g_pedometer.lastPeakMs == 0UL)
                                  ? STEP_MAX_INTERVAL_MS
                                  : (nowMs - g_pedometer.lastPeakMs);

        if (dtMs >= STEP_MIN_INTERVAL_MS) {
            if (dtMs <= STEP_MAX_INTERVAL_MS) {
                if (g_pedometer.walkingConfirmed) {
                    g_pedometer.unsealedBatchSteps++;
                } else {
                    g_pedometer.pendingSteps++;
                    if (g_pedometer.pendingSteps >= WALK_CONFIRM_STEPS) {
                        g_pedometer.walkingConfirmed = true;
                        g_pedometer.unsealedBatchSteps += g_pedometer.pendingSteps;
                        g_pedometer.pendingSteps = 0UL;
                    }
                }
            } else {
                // Start of a new potential walking sequence
                g_pedometer.pendingSteps     = 1UL;
                g_pedometer.walkingConfirmed = false;
            }
            g_pedometer.lastPeakMs = nowMs;
        }
        // Peaks faster than STEP_MIN_INTERVAL_MS are treated as mechanical ringing/bounce
    } else if (g_pedometer.aboveThreshold && (dynamicG <= STEP_LOW_THRESHOLD_G)) {
        g_pedometer.aboveThreshold = false;
    }
}

// ====================================================================
// NETWORK & THINGSPEAK RECORDER (NON-BLOCKING FIFO QUEUE)
// ====================================================================
static void serviceWiFiAndCloud(uint32_t nowMs) {
    if (!g_wifiConfigured) {
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        if ((nowMs - g_lastWifiAttemptMs) >= WIFI_RETRY_INTERVAL_MS) {
            g_lastWifiAttemptMs = nowMs;
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        }
        return;
    }

    if (!g_cloudConfigured || g_state == SystemState::TAMPER_ALERT) {
        return;
    }

    if (g_nextUnsyncedIdx >= g_chainLength) {
        return;
    }

    if (g_hasAttemptedCloud && ((nowMs - g_lastCloudTxMs) < THINGSPEAK_MIN_INTERVAL_MS)) {
        return;
    }

    Block& target = g_ledger[g_nextUnsyncedIdx];
    char payload[512];
    int n = snprintf(
        payload,
        sizeof(payload),
        "api_key=%s&field1=%lu&field2=%lu&field3=%lu&field4=%lu&field5=%lu&field6=%lu&field7=%s&field8=%s&status=VALID_BLK_%lu",
        THINGSPEAK_API_KEY,
        static_cast<unsigned long>(target.index),
        static_cast<unsigned long>(target.batchSteps),
        static_cast<unsigned long>(target.cumulativeSteps),
        static_cast<unsigned long>(target.rejectedSpikes),
        static_cast<unsigned long>(target.nonce),
        static_cast<unsigned long>(target.timestampSec),
        target.prevHash,
        target.hash,
        static_cast<unsigned long>(target.index)
    );

    g_hasAttemptedCloud = true;
    g_lastCloudTxMs     = nowMs;

    if (n <= 0 || static_cast<size_t>(n) >= sizeof(payload)) {
        Serial.println("[CLOUD ERR] Payload buffer overflow prevented");
        return;
    }

    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(THINGSPEAK_URL)) {
        Serial.println("[CLOUD ERR] http.begin() failed");
        return;
    }

    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    int httpCode = http.POST(reinterpret_cast<uint8_t*>(payload), static_cast<size_t>(n));
    String body = (httpCode > 0) ? http.getString() : String("0");
    http.end();

    long entryId = body.toInt();
    if (httpCode == 200 && entryId > 0L) {
        target.syncedToCloud = true;
        g_nextUnsyncedIdx++;
        snprintf(
            g_statusBanner,
            sizeof(g_statusBanner),
            "CLOUD OK #%lu",
            static_cast<unsigned long>(target.index)
        );
        Serial.printf(
            "[CLOUD OK] Block #%lu anchored -> ThingSpeak Entry #%ld\n",
            static_cast<unsigned long>(target.index),
            entryId
        );
    } else {
        Serial.printf(
            "[CLOUD RETRY] Block #%lu HTTP=%d resp='%s' (retry in 15s)\n",
            static_cast<unsigned long>(target.index),
            httpCode,
            body.c_str()
        );
    }
}

// ====================================================================
// DISPLAY / UI LAYER (4 Hz CONSERVATIVE LAYOUT FOR STICK S3 / C+)
// ====================================================================
static void renderDisplay(uint32_t nowMs) {
    if ((nowMs - g_lastUiDrawMs) < UI_REFRESH_INTERVAL_MS) {
        return;
    }
    g_lastUiDrawMs = nowMs;

    const bool tampered = (g_state == SystemState::TAMPER_ALERT || !g_lastAudit.valid);
    const uint16_t bgColor = tampered ? TFT_RED : TFT_BLACK;
    const uint16_t fgColor = TFT_WHITE;

    M5.Display.startWrite();
    M5.Display.fillScreen(bgColor);
    M5.Display.setTextSize(1);

    // Header bar
    M5.Display.setTextColor(tampered ? TFT_YELLOW : TFT_CYAN, bgColor);
    M5.Display.setCursor(4, 4);
    M5.Display.printf("L9 CHAIN PEDO | %s", tampered ? "TAMPERED!" : "VALID");

    // Network & Sync indicator
    M5.Display.setTextColor(fgColor, bgColor);
    M5.Display.setCursor(4, 18);
    const char* wifiTxt = !g_wifiConfigured
                              ? "OFFLINE"
                              : (WiFi.status() == WL_CONNECTED ? "WIFI:OK" : "WIFI:..");
    M5.Display.printf("%s | Sync:%u/%u",
                      wifiTxt,
                      static_cast<unsigned>(g_nextUnsyncedIdx),
                      static_cast<unsigned>(g_chainLength));

    if (tampered) {
        M5.Display.setTextColor(TFT_YELLOW, bgColor);
        M5.Display.setCursor(4, 38);
        M5.Display.printf("AUDIT FAILED!");
        M5.Display.setCursor(4, 54);
        M5.Display.printf("Block #%ld", static_cast<long>(g_lastAudit.failedIndex));
        M5.Display.setCursor(4, 70);
        M5.Display.printf("%s", g_lastAudit.reason);
        M5.Display.setTextColor(fgColor, bgColor);
        M5.Display.setCursor(4, 96);
        M5.Display.printf("Hold BtnB >1.5s to Reset");
    } else {
        const Block& tip = g_ledger[g_chainLength - 1U];

        M5.Display.setTextColor(TFT_GREEN, bgColor);
        M5.Display.setCursor(4, 34);
        M5.Display.printf("Batch Steps : %lu (%s)",
                          static_cast<unsigned long>(g_pedometer.unsealedBatchSteps),
                          g_pedometer.walkingConfirmed ? "WALK" : "IDLE");

        M5.Display.setTextColor(fgColor, bgColor);
        M5.Display.setCursor(4, 48);
        M5.Display.printf("Total Sealed: %lu", static_cast<unsigned long>(g_cumulativeSteps));

        M5.Display.setCursor(4, 62);
        M5.Display.printf("Rej Noise   : %lu", static_cast<unsigned long>(g_pedometer.unsealedRejectedSpikes));

        M5.Display.setTextColor(TFT_YELLOW, bgColor);
        M5.Display.setCursor(4, 78);
        M5.Display.printf("Tip #%lu N:%lu",
                          static_cast<unsigned long>(tip.index),
                          static_cast<unsigned long>(tip.nonce));

        M5.Display.setCursor(4, 92);
        M5.Display.printf("H:%.16s", tip.hash);

        M5.Display.setTextColor(TFT_CYAN, bgColor);
        M5.Display.setCursor(4, 108);
        M5.Display.printf("%s", g_statusBanner);

        M5.Display.setTextColor(TFT_LIGHTGREY, bgColor);
        M5.Display.setCursor(4, 122);
        M5.Display.printf("A:Mine  B:Tamper/Hold:Rst");
    }

    M5.Display.endWrite();
}

// ====================================================================
// ARDUINO LIFECYCLE
// ====================================================================
void setup() {
    Serial.begin(115200);
    delay(200);

    auto cfg = M5.config();
    M5.begin(cfg);

    M5.Display.setRotation(DISPLAY_ROTATION);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setCursor(4, 4);
    M5.Display.println("Init Lesson 9...");

    M5.BtnA.setHoldThresh(BTN_HOLD_THRESH_MS);
    M5.BtnB.setHoldThresh(BTN_HOLD_THRESH_MS);

    g_imuAvailable = M5.Imu.isEnabled();
    Serial.printf("[INIT] IMU Enabled: %s\n", g_imuAvailable ? "YES" : "NO");

    g_wifiConfigured =
        (strlen(WIFI_SSID) > 0U) && (strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0);
    g_cloudConfigured =
        (strlen(THINGSPEAK_API_KEY) > 0U) &&
        (strcmp(THINGSPEAK_API_KEY, "YOUR_THINGSPEAK_WRITE_API_KEY") != 0);

    if (g_wifiConfigured) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        g_lastWifiAttemptMs = millis();
        Serial.printf("[INIT] WiFi STA started for SSID '%s'\n", WIFI_SSID);
    } else {
        Serial.println("[INIT] Offline classroom mode (Wi-Fi not configured).");
    }

    resetLedgerToGenesis();
}

void loop() {
    M5.update();
    const uint32_t nowMs = millis();

    // Button Controls
    if (M5.BtnB.wasHold()) {
        Serial.println("[CTRL] BtnB Hold -> Resetting Ledger to Genesis");
        resetLedgerToGenesis();
    } else if (M5.BtnB.wasClicked()) {
        if (g_state == SystemState::COLLECTING) {
            simulateFraudTamperAttack();
        }
    }

    if (g_state == SystemState::COLLECTING) {
        if (M5.BtnA.wasHold()) {
            g_lastAudit = verifyChain();
            snprintf(
                g_statusBanner,
                sizeof(g_statusBanner),
                g_lastAudit.valid ? "AUDIT OK (%u BLKS)" : "AUDIT FAIL #%ld",
                g_lastAudit.valid ? static_cast<unsigned>(g_chainLength)
                                  : static_cast<long>(g_lastAudit.failedIndex)
            );
            Serial.printf("[AUDIT] Manual Check: %s\n", g_lastAudit.reason);
            if (!g_lastAudit.valid) {
                g_state = SystemState::TAMPER_ALERT;
            }
        } else if (M5.BtnA.wasClicked()) {
            sealAndMineNewBlock();
        }

        updatePedometer(nowMs);
    }

    serviceWiFiAndCloud(nowMs);
    renderDisplay(nowMs);
}

```

---

### 3.4 `tools/verify_thingspeak_ledger.py` (Independent MBA Audit Tool)

MBA students download their ThingSpeak channel CSV (`Export recent data -> CSV`) and run this zero-dependency Python 3 script to independently verify that **nobody altered the spreadsheet or ThingSpeak history**.

```python
#!/usr/bin/env python3
"""
Lesson 9 Independent Blockchain Auditor for ThingSpeak CSV Exports.
Verifies SHA-256 preimage integrity, Proof-of-Work, and prevHash linkage.
"""

import csv
import hashlib
import sys

GENESIS_PREV_HASH = "0" * 64
POW_DIFFICULTY = 2


def compute_hash(row: dict) -> str:
    # Must match C++ formatBlockPreimage() verbatim:
    # index|timestampSec|batchSteps|cumulativeSteps|rejectedSpikes|prevHash|nonce
    preimage = (
        f"{int(row['field1'])}|"
        f"{int(row['field6'])}|"
        f"{int(row['field2'])}|"
        f"{int(row['field3'])}|"
        f"{int(row['field4'])}|"
        f"{row['field7'].strip()}|"
        f"{int(row['field5'])}"
    )
    return hashlib.sha256(preimage.encode("ascii")).hexdigest()


def audit_csv(csv_path: str) -> int:
    with open(csv_path, newline="", encoding="utf-8") as f:
        rows = [r for r in csv.DictReader(f) if r.get("field1")]

    if not rows:
        print("[FAIL] No valid block records found in CSV.")
        return 1

    print(f"Auditing {len(rows)} ThingSpeak ledger records from: {csv_path}\n")
    prev_hash_expected = GENESIS_PREV_HASH
    failures = 0

    for i, row in enumerate(rows):
        blk_idx = int(row["field1"])
        recorded_prev = row["field7"].strip()
        recorded_hash = row["field8"].strip()
        recomputed = compute_hash(row)

        errors = []
        if recorded_prev != prev_hash_expected:
            errors.append("PREV_HASH_BROKEN")
        if recomputed != recorded_hash:
            errors.append("HASH_MISMATCH (DATA TAMPERED)")
        if not recorded_hash.startswith("0" * POW_DIFFICULTY):
            errors.append("POW_DIFFICULTY_FAILED")

        if errors:
            failures += 1
            print(f"[FAIL] Entry {i} (Block #{blk_idx}): {', '.join(errors)}")
            print(f"       Recorded : {recorded_hash}")
            print(f"       Expected : {recomputed}")
        else:
            print(
                f"[PASS] Block #{blk_idx:02d} | Batch={row['field2']:>4} "
                f"| Cum={row['field3']:>5} | Rej={row['field4']:>3} "
                f"| Nonce={row['field5']:>4} | Hash={recorded_hash[:16]}..."
            )

        prev_hash_expected = recorded_hash

    print("\n" + "=" * 60)
    if failures == 0:
        print("AUDIT RESULT: 100% CRYPTOGRAPHICALLY VERIFIED.")
        return 0
    print(f"AUDIT RESULT: FAILED ({failures} integrity violation(s) detected).")
    return 2


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Usage: python3 verify_thingspeak_ledger.py <thingspeak_feeds.csv>")
        sys.exit(1)
    sys.exit(audit_csv(sys.argv[1]))

```

---

## 4. Lesson 9 Classroom Journey, Test Procedures & Acceptance Criteria

### 4.1 Pre-Class Bench Verification (Engineer Checklist)

| Test ID | Procedure | Expected Output | Acceptance Criterion |
| --- | --- | --- | --- |
| **T1 — Build & Flash** | Run `pio run -e m5stack-s3 -t upload` and open `pio device monitor -b 115200`. | Serial prints `[INIT] IMU Enabled: YES` and `[GENESIS] idx=0 ... hash=00...`. | Zero compiler warnings/errors; Genesis hash starts with `00`. |
| **T2 — Noise Rejection** | Tap device on desk 2 times, wait 2 seconds. | `Batch Steps` stays `0`; `Rej Noise` increments to `2`. | Isolated non-walking impacts never enter `Batch Steps`. |
| **T3 — Walking Calibration** | Walk 10 natural steps holding Stick S3. | After 4th step, status flips `IDLE -> WALK`; `Batch Steps` reads `9–11`. | Step error within ±10% (if off, tune `STEP_HIGH_THRESHOLD_G` in `config.h`). |
| **T4 — Mining & Rate Limit** | Press BtnA twice within 3 seconds. | Both blocks mine locally (`#1`, `#2`); Cloud syncs `#0` immediately, `#1` after 15 s, `#2` after 30 s. | Zero dropped blocks; `Sync:3/3` reached without HTTP `0` rejection. |
| **T5 — Tamper Detection** | Press BtnB once after Block #1 exists. | Screen turns **RED**; displays `Block #1` and `HASH MISMATCH`. | Tamper detected deterministically; BtnB Hold restores Genesis cleanly. |

### 4.2 MBA Classroom Lab Exercises (90-Minute Session)

1. **Exercise A — Honest Operations & Edge Validation (25 min):**
* Students shake the M5Stack twice (simulating lazy fraud) and observe `Rej Noise` incrementing while `Batch Steps` remains `0`.
* Students walk 15–20 steps across the room, press **BtnA** to seal Block #1, walk another 15–20 steps, and press **BtnA** to seal Block #2.
* Students observe live charts populating on ThingSpeak (Fields 1–6) and inspect the `prevHash` (`field7`) of Block #2 matching the `hash` (`field8`) of Block #1.


2. **Exercise B — Insider Fraud Simulation (20 min):**
* Frame the scenario: *A corporate wellness vendor pays $50/month for verified walking targets. An insider alters Block #1 on the device to add +5,000 steps.*
* Press **BtnB**. Screen locks RED (`FRAUD BLK#1 / HASH MISMATCH`).
* Discussion: Why did changing 1 number break the entire audit, and why couldn't the insider easily hide it once ThingSpeak already anchored Block #1's original hash?


3. **Exercise C — Independent External Audit (25 min):**
* Export the ThingSpeak CSV feed and run `python3 tools/verify_thingspeak_ledger.py feeds.csv` -> **`100% CRYPTOGRAPHICALLY VERIFIED`**.
* Ask students to open the CSV in Excel, change `field2` in row 2 by just `1` step, save, and re-run the Python auditor -> immediate `[FAIL] HASH_MISMATCH`.


4. **MBA Debrief — ROI & Governance (20 min):**
* Compare cost/complexity of a central SQL database vs. permissioned ledger (Hyperledger) vs. public chain (Ethereum) vs. IoT hash-anchoring (this lab's pattern).



---

## 5. Hostile Engineering Review (Known Risks & Stage 2 Roadmap)

| Risk Area | Current Stage 1 Behavior | Production Remediation (Stage 2) |
| --- | --- | --- |
| **Volatile RAM Ledger** | Power cycling wipes `g_ledger[64]` and resets `index` to `0`. | Persist ledger blocks to ESP32 NVS or LittleFS (`SPIFFS/LittleFS`) and reload chain tip on boot. |
| **Plaintext HTTP Transport** | `THINGSPEAK_API_KEY` travels unencrypted over `http://`. | Switch to `WiFiClientSecure` + pinned DigiCert/ThingSpeak Root CA over HTTPS (`443`). |
| **Uptime Timestamps** | `timestampSec = millis()/1000` resets on reboot; not legal wall-clock time. | Sync `configTime()` via NTP before mining and record Unix epoch seconds. |
| **Single-Device Authority** | Device signs nothing with an asymmetric private key; anyone with the ThingSpeak Write API key could POST synthetic valid blocks. | Provision ECDSA P-256 hardware keypair (e.g., ATECC608B or ESP32-S3 eFuse/DS peripheral) and sign each block hash. |
| **Blocking `http.POST()**` | `HTTPClient::POST` can block the main loop for up to `HTTP_TIMEOUT_MS` (5 s) on poor campus Wi-Fi, temporarily pausing 50 Hz IMU sampling during upload. | Move `serviceWiFiAndCloud()` to a dedicated FreeRTOS task pinned to Core 0 while Core 1 runs the 50 Hz IMU DSP and UI via a mutex-protected ring buffer. |
