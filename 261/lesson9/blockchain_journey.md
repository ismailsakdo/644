# Lesson 9: Blockchain Mechanics for Business & Auditable IoT (M5Stack Stick S3 + ThingSpeak)

---

## PROJECT STATE

| Field | Status |
| :--- | :--- |
| **CURRENT JOURNEY** | Lesson 9 — Auditable IoT Pedometer with Local Hash-Chain & ThingSpeak Recorder |
| **CURRENT OBJECTIVE** | Design and implement a tamper-evident step-counting IoT node that demonstrates blockchain mechanics (hashing, chaining, Proof-of-Work, immutability, auditability) for MBA students. |
| **KNOWN HARDWARE** | **USER-PROVIDED FACT**: M5Stack Stick S3 (`ESP32-S3-PICO-1-N8R8`), onboard IMU, onboard Buttons, onboard Display. Fallback: M5StickC / M5StickC Plus. |
| **KNOWN SOFTWARE** | **USER-PROVIDED FACT**: PlatformIO, Arduino framework, `m5stack/M5Unified`, `m5stack/M5GFX`. Standard ESP32 Arduino libraries (`WiFi`, `HTTPClient`, `mbedtls/md.h`). |
| **CONFIRMED INTERFACES** | M5Unified hardware abstraction for IMU (`M5.Imu`), Buttons (`M5.BtnA`, `M5.BtnB`), Display (`M5.Display`). HTTP REST API for ThingSpeak (`/update`). |
| **KNOWN UNKNOWNS** | Exact GPIO pinout for M5Stack Stick S3 IMU/Buttons/Display (**UNKNOWN — REQUIRES VERIFICATION**; mitigated by delegating pin mapping to `M5Unified`). Exact ThingSpeak Channel ID and Write API Key (**UNKNOWN — USER MUST SUPPLY**). |
| **DEPENDENCIES** | 2.4 GHz Wi-Fi network, ThingSpeak account with 1 active Channel (7 fields enabled). |
| **DO NOT IMPLEMENT YET** | Smart contracts (Ethereum/Solidity), asymmetric ECDSA device signing, distributed P2P consensus across multiple ESP32 nodes, NVS flash persistence across deep sleep. |

---

## 1. MBA Business Context: Why Blockchain + IoT?

### The Business Problem ("The Oracle & Trust Problem")
In corporate wellness programs, health insurance discounts (e.g., Vitality-style step incentives), or ESG supply-chain audits, companies pay financial rewards based on sensor data.
- **Traditional IoT Architecture:** Sensor $\rightarrow$ Cloud Database.
- **Business Vulnerability:** If a user, rogue admin, or intermediary alters the database or spoofs sensor logs, there is no cryptographic proof of *when* or *where* the data was altered.

### The Blockchain Solution (Applied to This Lesson)
Instead of sending raw, disconnected step counts, the M5Stack Stick S3 acts as an **Edge Ledger Node**:
1. **Batching (Transactions $\rightarrow$ Block):** Recognized walking steps are accumulated into a verified batch.
2. **Cryptographic Linking (Hash Chaining):** Each new block includes the SHA-256 hash of the previous block (`prevHash`). Changing any historical step count invalidates every subsequent hash.
3. **Proof-of-Work (Mining / Rate-Limiting):** The device must find a `nonce` such that `SHA256(blockData)` starts with a target prefix (e.g., `"00"`). This demonstrates computational cost and Sybil resistance.
4. **Public Auditable Recorder (ThingSpeak):** ThingSpeak acts as an **append-only off-chain mirror / public bulletin board**. Once a block's hash and step count are published to ThingSpeak, any auditor (MBA student) can export the CSV and mathematically verify whether the ledger was tampered with.

### Business Use-Case Mapping Table

| Blockchain Concept | Embedded Implementation (M5 Stick S3) | MBA Business Equivalent |
| :--- | :--- | :--- |
| **Transaction** | Validated walking step (IMU filtered) | Individual auditable event (e.g., delivery scan, step) |
| **Block** | Sealed batch of steps + metadata + nonce | Financial ledger page / audit batch |
| **SHA-256 Hash** | 64-char hex fingerprint via `mbedTLS` | Tamper-evident digital seal |
| **Previous Hash (`prevHash`)** | Hash of Block $N-1$ embedded in Block $N$ | Unbreakable audit trail |
| **Proof-of-Work (`nonce`)** | Iterative search for leading `"00"` | Anti-spam / consensus work proof |
| **Tamper Simulation (`BtnB`)** | Modifies historical block in RAM | Fraudulent accounting / data manipulation |
| **ThingSpeak Channel** | Time-series HTTP recorder | Shared external audit log / regulator portal |

---

## 2. Hardware-First Engineering Stack

Following the strict bottom-up engineering order:

```text
HARDWARE             : M5Stack Stick S3 (ESP32-S3-PICO-1-N8R8) + Onboard IMU + Buttons + LCD
  ↓
ELECTRICAL INTERFACE : Internal I2C (IMU), GPIO (Buttons), SPI (LCD) [Abstracted by M5Unified]
  ↓
PROTOCOL             : I2C sensor reads (internal), Wi-Fi 802.11 b/g/n, HTTP/1.1 GET
  ↓
DRIVER               : m5stack/M5Unified (board auto-detect), m5stack/M5GFX, ESP32 WiFi/HTTPClient
  ↓
PARSER               : 3-axis accelerometer magnitude calculation: a_mag = sqrt(ax^2 + ay^2 + az^2)
  ↓
DATA MODEL           : StepDetector state + Block struct + Local Blockchain Ring/Array
  ↓
APPLICATION LOGIC    : Step recognition -> Block sealing (PoW) -> Chain verification -> Tamper demo
  ↓
DISPLAY / UI         : M5.Display live dashboard (Steps, Block #, Hash Prefix, Chain Status)
  ↓
STORAGE              : In-RAM local chain (max 32 blocks for classroom demo)
  ↓
NETWORK / CLOUD      : ThingSpeak REST API (15-second rate-limit enforced)
```

### Confirmed Facts, Assumptions, and Unknowns
- **USER-PROVIDED FACT:** Target board is M5Stack Stick S3 (`esp32-s3-devkitc-1` with `qio_opi` PSRAM and 8MB partition in PlatformIO).
- **ASSUMPTION:** The IMU outputs acceleration in units of $g$ (standard for `M5.Imu.getAccel(&ax, &ay, &az)` where stationary gravity $\approx 1.0\,g$).
- **ASSUMPTION:** ThingSpeak Free Tier is used, enforcing a minimum **15,000 ms** interval between HTTP updates.
- **UNKNOWN — REQUIRES VERIFICATION:** Exact physical IMU IC revision on the user's specific Stick S3 batch (e.g., BMI270 vs MPU6886). Mitigated by using `M5.Imu` unified driver.

---

## 3. System Architecture & State Machine

### Data Flow Diagram

```text
[Onboard IMU] --(50 Hz)--> [Magnitude & Peak Filter] --> (Pending Steps)
                                                               |
[Button A: SEAL BLOCK] ----------------------------------------+
                                                               v
                                                   [Mine Block (SHA-256 PoW)]
                                                               |
                                                               v
[Button B: TAMPER DEMO] ---> [Corrupt Block #1] ---> [Verify Full Chain]
                                                               |
                                                               v
                                          +--------------------+--------------------+
                                          |                                         |
                                          v                                         v
                                   [M5.Display UI]                     [ThingSpeak HTTP API]
```

### Finite State Machine (FSM)

| State | Trigger / Condition | Action | Next State |
| :--- | :--- | :--- | :--- |
| `STATE_INIT` | Power-on / Reset | Init `M5Unified`, IMU, Wi-Fi, create Genesis Block (`#0`). | `STATE_COLLECTING` |
| `STATE_COLLECTING` | 20 ms tick (50 Hz) | Sample IMU, run step filter, update LCD. | `STATE_COLLECTING` |
| `STATE_MINING` | `BtnA` pressed (and pending steps > 0) | Construct Block $N$, run SHA-256 PoW loop until hash starts with `"00"`. | `STATE_SYNCING` |
| `STATE_SYNCING` | Block mined | If $\ge 15\,\text{s}$ since last upload, HTTP GET to ThingSpeak. Else queue/warn. | `STATE_COLLECTING` |
| `STATE_TAMPERED` | `BtnB` pressed (and chain length > 1) | Mutate `chain[1].batchSteps += 999` without re-mining. Run `verifyChain()`. | `STATE_SYNCING` (reports `valid=0`) |

---

## 4. Data Model & ThingSpeak Ledger Mapping

### Block Structure (`struct StepBlock`)
Each block hashes the following canonical string:
`index|timestamp_ms|deviceId|batchSteps|totalSteps|prevHash|nonce`

### ThingSpeak Channel Configuration
Create a ThingSpeak Channel with the following 7 fields:

| ThingSpeak Field | Data Mapped | Purpose in MBA Audit |
| :--- | :--- | :--- |
| `field1` | `blockIndex` | Sequential block number ($0, 1, 2, \dots$) |
| `field2` | `batchSteps` | Recognized walking steps in this block |
| `field3` | `totalSteps` | Cumulative verified steps |
| `field4` | `nonce` | Proof-of-Work iterations required |
| `field5` | `hashNumeric` | First 6 hex chars of Block Hash converted to `uint32_t` (for plotting) |
| `field6` | `chainValid` | `1` = Valid Chain, `0` = Tamper Detected! |
| `field7` | `mineTimeMs` | Time (ms) taken to mine the block (illustrates PoW cost) |
| `status` | `fullHash` | Full 64-char SHA-256 hash stored in ThingSpeak's status metadata |

---

## 5. File Structure

```text
lesson_09_blockchain_pedometer/
├── platformio.ini                   # Build config for M5Stack Stick S3 & M5StickC fallback
├── lesson_09_blockchain_iot_mba.md  # This Lesson 9 curriculum & engineering spec
└── src/
    └── main.cpp                     # Complete firmware (IMU + SHA-256 PoW + ThingSpeak)
```

---

## 6. Classroom Lab & Test Procedures

### Lab Exercise 1: Genesis & Honest Mining
1. Flash `src/main.cpp` with valid Wi-Fi credentials and ThingSpeak Write API Key.
2. Power on M5Stack Stick S3. Verify LCD displays `BLK: 0` (Genesis) and `VALID: YES`.
3. Walk 10–15 steps while holding the device. Verify `PEND` (pending steps) increments smoothly without double-counting.
4. Press **Button A** to seal Block #1.
5. Observe mining time (ms), `nonce`, and HTTP `200 OK` response on Serial Monitor (`115200` baud).
6. Open ThingSpeak dashboard and verify `field1=1`, `field2=10..15`, `field6=1`.

### Lab Exercise 2: The Fraud / Tamper Simulation (MBA Discussion)
1. Seal at least 2 blocks (`Block #1` and `Block #2`) so a chain exists.
2. Press **Button B** ("Inject Fraud"). The firmware artificially adds `999` fake steps to `Block #1` in memory *without* re-mining `Block #1` or `Block #2`.
3. Immediately observe:
   - LCD background/status flips to **RED (`TAMPERED!`)**.
   - Serial Monitor prints the exact mismatch between `Block #1` recalculated hash and `Block #2.prevHash`.
   - ThingSpeak receives an alert entry with `field6 = 0` (Chain Invalid).
4. **MBA Discussion Prompt:** *If an employee hacks the device to fake 999 steps for an insurance discount, why did the hash chain catch it? What would it take for the attacker to hide the fraud once Block #1's hash is already recorded on ThingSpeak?*

---

## 7. Acceptance Criteria

- [ ] Firmware compiles cleanly for `m5stack-s3` in PlatformIO without warnings.
- [ ] Stationary device registers `0` false steps over a 60-second window.
- [ ] Walking 20 steps registers within $\pm 2$ steps (90% accuracy).
- [ ] Pressing Button A produces a valid SHA-256 hash starting with `"00"`.
- [ ] Pressing Button B causes `verifyChain()` to return `false` and updates UI to `TAMPERED!`.
- [ ] ThingSpeak channel logs each sealed block while strictly respecting the $\ge 15\,\text{s}$ rate limit.
