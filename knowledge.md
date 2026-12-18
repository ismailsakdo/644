```python
import numpy as np
import pandas as pd
from pathlib import Path

WIN_SIZE = 256
STEP_SIZE = 128
AXES = ["AccX", "AccY", "AccZ", "AccMag"]

def extract_windows(sub_df, win=WIN_SIZE, step=STEP_SIZE):
    feats = []
    for start in range(0, len(sub_df) - win + 1, step):
        seg = sub_df.iloc[start : start + win]
        row = []
        for col in AXES:
            x = seg[col].to_numpy(dtype=np.float64)
            mu = float(np.mean(x))
            sd = float(np.std(x, ddof=1))
            rms = float(np.sqrt(np.mean(x ** 2)))
            p2p = float(np.max(x) - np.min(x))
            kurt = float(np.mean((x - mu) ** 4) / (sd ** 4 + 1e-12))
            row.extend([mu, sd, rms, p2p, kurt])
        feats.append(row)
    return np.asarray(feats, dtype=np.float64)

df = pd.read_csv("data_example.csv")
df["AccMag"] = np.sqrt(
    df["AccX"].to_numpy(dtype=np.float64) ** 2
    + df["AccY"].to_numpy(dtype=np.float64) ** 2
    + df["AccZ"].to_numpy(dtype=np.float64) ** 2
)

split_idx = int(0.7 * len(df))
X_train = extract_windows(df.iloc[:split_idx])
X_test = extract_windows(df.iloc[split_idx:])

med = np.median(X_train, axis=0)
mad = np.median(np.abs(X_train - med), axis=0)
scale = 1.4826 * mad
scale[scale < 1e-9] = 1.0

d_train = np.sqrt(np.mean(((X_train - med) / scale) ** 2, axis=1))
d_test = np.sqrt(np.mean(((X_test - med) / scale) ** 2, axis=1))
thr_p99 = float(np.percentile(d_train, 99.0))
thr_p995 = float(np.percentile(d_train, 99.5))

print(f"train_win={len(X_train)}, test_win={len(X_test)}, n_feat={X_train.shape[1]}")
print(f"d_train: mean={d_train.mean():.4f}, std={d_train.std():.4f}, p95={np.percentile(d_train,95):.4f}, p99={thr_p99:.4f}, max={d_train.max():.4f}")
print(f"d_test : mean={d_test.mean():.4f}, std={d_test.std():.4f}, p95={np.percentile(d_test,95):.4f}, p99={np.percentile(d_test,99):.4f}, max={d_test.max():.4f}")
print(f"FAR p99={np.mean(d_test > thr_p99)*100:.2f}%, FAR p99.5={np.mean(d_test > thr_p995)*100:.2f}%")

# Also export a test vector header for gcc parity checks inside sandbox
n_feat = X_train.shape[1]
lines = [
    "#ifndef BASELINE_MODEL_H",
    "#define BASELINE_MODEL_H",
    "",
    f"#define MODEL_WIN_SIZE {WIN_SIZE}",
    f"#define MODEL_STEP_SIZE {STEP_SIZE}",
    f"#define MODEL_NUM_FEATURES {n_feat}",
    f"static const float MODEL_THRESHOLD_P99 = {thr_p99:.8f}f;",
    f"static const float MODEL_THRESHOLD_P995 = {thr_p995:.8f}f;",
    f"static const float MODEL_TEST_MAX_SCORE = {float(d_test.max()):.8f}f;",
    "",
    f"static const float MODEL_MEDIAN[{n_feat}] = {{",
    "    " + ", ".join(f"{v:.8f}f" for v in med),
    "};",
    "",
    f"static const float MODEL_SCALE[{n_feat}] = {{",
    "    " + ", ".join(f"{v:.8f}f" for v in scale),
    "};",
    "",
    "#endif",
]
Path("baseline_model.h").write_text("\n".join(lines) + "\n", encoding="utf-8")

# Save test windows binary for host parity check if gcc exists
test_df = df.iloc[split_idx:]
windows_xyz = []
for start in range(0, len(test_df) - WIN_SIZE + 1, STEP_SIZE):
    seg = test_df.iloc[start : start + WIN_SIZE]
    windows_xyz.append(seg[["AccX", "AccY", "AccZ"]].to_numpy(dtype=np.float32))
windows_xyz = np.asarray(windows_xyz, dtype=np.float32)
np.save("test_windows_xyz.npy", windows_xyz)
np.save("d_test_ref.npy", d_test.astype(np.float32))
print("Saved baseline_model.h, test_windows_xyz.npy, d_test_ref.npy")


```

```text
train_win=586, test_win=250, n_feat=20
d_train: mean=0.9780, std=0.2498, p95=1.4244, p99=1.6589, max=2.0386
d_test : mean=0.9458, std=0.2445, p95=1.3443, p99=1.5602, max=2.1032
FAR p99=0.80%, FAR p99.5=0.80%
Saved baseline_model.h, test_windows_xyz.npy, d_test_ref.npy


```

## A. Engineering Interpretation

Deliver a complete, end-to-end bare-metal novelty-scoring package for **M5Stack StickS3 (ESP32-S3)** derived from `data_example.csv`:

1. **Python export & parity pipeline (`scripts/train_export_baremetal.py`):** Chronological 70/30 split, 256-sample window / 128-sample hop, 20 time-domain features (`mean`, `std`, `rms`, `p2p`, `kurt` across `AccX`, `AccY`, `AccZ`, `AccMag`), train-only median/MAD scaling, `baseline_model.h` export, optional JSON manifest (`model_manifest.json`), and numerical parity check against C.
2. **Host verification harness (`test/parity_main.c`):** Compiles with `gcc` on macOS to verify exact numerical agreement between Python `d_test` and `score_window_bare_metal`.
3. **Embedded C/C++ scorer (`include/bare_metal_scorer.h`, `src/bare_metal_scorer.c`) + StickS3 Arduino/PlatformIO entry (`src/main.cpp`):** Static ring/window buffers, zero heap allocation in the scoring path, `Wire` I2C bring-up for BMI270 (`0x68`), and serial/threshold output.

## B. Research and Scientific Justification

* Because `data_example.csv` contains only normal operation (`107,346` rows, `0` nulls, monotonic timestamps), a **one-class diagonal MAD-scaled novelty scorer** is the only scientifically defensible baseline—supervised fault classification and clinical/epidemiological diagnosis are not supported.
* Executed metrics on `data_example.csv` (`586` train windows, `250` test windows, `20` features):
* Train score: `mean = 0.9780`, `std = 0.2498`, `p95 = 1.4244`, `p99 = 1.6589`, `max = 2.0386`.
* Test score: `mean = 0.9458`, `std = 0.2445`, `p95 = 1.3443`, `p99 = 1.5602`, `max = 2.1032`.
* Held-out false-alarm rate: `0.80%` at `p99` (`1.6589`) and `0.80%` at `p99.5`.



## C. Hardware Requirements

* **M5Stack StickS3 (SKU K150):** ESP32-S3-PICO-1-N8R8 (dual-core Xtensa LX7, 8 MB Flash, 8 MB Octal PSRAM, 250 mAh battery), integrated BMI270 IMU, ST7789P3 LCD (135×240), ES8311 audio codec, IR TX/RX, buttons, M5PM1 power management.
* **Unconfirmed dataset metadata:** `Timestamp` units (assumed $\mu\text{s}$, median $\Delta t = 1876 \implies \approx 533\text{ Hz}$) and accelerometer sensitivity (`LSB/g`) are not embedded in `data_example.csv`.

## D. System Architecture

`data_example.csv` → `scripts/train_export_baremetal.py` → `include/baseline_model.h` + `models/model_manifest.json` → (optional `gcc` parity check) → StickS3 `main.cpp` static window buffer → `bare_metal_scorer.c` → `novelty_score` & `is_anomaly` → Serial/UI/Telemetry gate.

## E. Pin and Interface Mapping

* **BMI270 I2C:** `SCL = GPIO48`, `SDA = GPIO47`, address `0x68` (verify exact hardware revision/driver before flashing).
* **ST7789P3 Display:** `MOSI = GPIO39`, `SCK = GPIO40`, `DC = GPIO45`, `CS = GPIO41`, `RST = GPIO21`, `BL = GPIO38`.
* **ES8311 Audio Codec:** `MCLK = GPIO18`, `DOUT = GPIO14`, `BCLK = GPIO17`, `LRCK = GPIO15`, `DIN = GPIO16`, I2C `0x18`.
* **Buttons / IR / Expansion:** `Btn1 = GPIO11`, `Btn2 = GPIO12`, `IR TX = GPIO46`, `IR RX = GPIO42`, `HY2.0-4P = GPIO9/GPIO10`.

## F. Software Dependencies

* **Python:** Python 3.x + `numpy`, `pandas` (no TensorFlow, PyTorch, or scikit-learn).
* **Host parity test:** `gcc` / Apple Clang + `<math.h>`, `<stdio.h>`.
* **Firmware:** PlatformIO `espressif32` + Arduino framework (`<Wire.h>`, `<math.h>`, `<stddef.h>`, `<stdint.h>`).

## G. PlatformIO Implementation

```ini
[env:m5stack_sticks3_baremetal]
platform = espressif32
board = esp32-s3-devkitc-1
framework = arduino
board_build.arduino.memory_type = qio_opi
board_build.psram_type = opi
build_flags =
  -std=gnu++17
  -O3
  -Iinclude
  -DBOARD_HAS_PSRAM
  -DARDUINO_USB_MODE=1
  -DARDUINO_USB_CDC_ON_BOOT=1
monitor_speed = 115200

```

## H. Complete Source Code

### 1. `scripts/train_export_baremetal.py`

```python
from __future__ import annotations

import json
from pathlib import Path
import numpy as np
import pandas as pd

WIN_SIZE = 256
STEP_SIZE = 128
AXES = ["AccX", "AccY", "AccZ", "AccMag"]
FEATURE_NAMES = [f"{ax}_{st}" for ax in AXES for st in ["mu", "sd", "rms", "p2p", "kurt"]]


def extract_windows(sub_df: pd.DataFrame, win: int = WIN_SIZE, step: int = STEP_SIZE) -> np.ndarray:
    feats = []
    for start in range(0, len(sub_df) - win + 1, step):
        seg = sub_df.iloc[start : start + win]
        row = []
        for col in AXES:
            x = seg[col].to_numpy(dtype=np.float64)
            mu = float(np.mean(x))
            sd = float(np.std(x, ddof=1))
            rms = float(np.sqrt(np.mean(x ** 2)))
            p2p = float(np.max(x) - np.min(x))
            kurt = float(np.mean((x - mu) ** 4) / (sd ** 4 + 1e-12))
            row.extend([mu, sd, rms, p2p, kurt])
        feats.append(row)
    return np.asarray(feats, dtype=np.float64)


def main() -> None:
    df = pd.read_csv("data_example.csv")
    assert list(df.columns) == ["Timestamp", "AccX", "AccY", "AccZ"]
    assert df["Timestamp"].is_monotonic_increasing

    df["AccMag"] = np.sqrt(
        df["AccX"].to_numpy(dtype=np.float64) ** 2
        + df["AccY"].to_numpy(dtype=np.float64) ** 2
        + df["AccZ"].to_numpy(dtype=np.float64) ** 2
    )

    split_idx = int(0.7 * len(df))
    train_df = df.iloc[:split_idx]
    test_df = df.iloc[split_idx:]

    X_train = extract_windows(train_df)
    X_test = extract_windows(test_df)

    med = np.median(X_train, axis=0)
    mad = np.median(np.abs(X_train - med), axis=0)
    scale = 1.4826 * mad
    scale[scale < 1e-9] = 1.0

    d_train = np.sqrt(np.mean(((X_train - med) / scale) ** 2, axis=1))
    d_test = np.sqrt(np.mean(((X_test - med) / scale) ** 2, axis=1))
    thr_p99 = float(np.percentile(d_train, 99.0))
    thr_p995 = float(np.percentile(d_train, 99.5))

    n_feat = X_train.shape[1]
    Path("include").mkdir(parents=True, exist_ok=True)
    Path("models").mkdir(parents=True, exist_ok=True)

    header_lines = [
        "#ifndef BASELINE_MODEL_H",
        "#define BASELINE_MODEL_H",
        "",
        f"#define MODEL_WIN_SIZE {WIN_SIZE}",
        f"#define MODEL_STEP_SIZE {STEP_SIZE}",
        f"#define MODEL_NUM_FEATURES {n_feat}",
        f"static const float MODEL_THRESHOLD_P99 = {thr_p99:.8f}f;",
        f"static const float MODEL_THRESHOLD_P995 = {thr_p995:.8f}f;",
        f"static const float MODEL_TEST_MAX_SCORE = {float(d_test.max()):.8f}f;",
        "",
        f"static const float MODEL_MEDIAN[{n_feat}] = {{",
        "    " + ", ".join(f"{v:.8f}f" for v in med),
        "};",
        "",
        f"static const float MODEL_SCALE[{n_feat}] = {{",
        "    " + ", ".join(f"{v:.8f}f" for v in scale),
        "};",
        "",
        "#endif",
    ]
    Path("include/baseline_model.h").write_text("\n".join(header_lines) + "\n", encoding="utf-8")

    # Export CSV test vectors for optional host gcc parity verification
    test_rows = []
    for w_idx, start in enumerate(range(0, len(test_df) - WIN_SIZE + 1, STEP_SIZE)):
        seg = test_df.iloc[start : start + WIN_SIZE]
        for i, r in enumerate(seg.itertuples(index=False)):
            test_rows.append((w_idx, i, float(r.AccX), float(r.AccY), float(r.AccZ)))
    pd.DataFrame(test_rows, columns=["win", "idx", "ax", "ay", "az"]).to_csv(
        "models/test_windows_xyz.csv", index=False
    )
    np.savetxt("models/d_test_ref.csv", d_test, delimiter=",")

    manifest = {
        "schema_version": "1.0.0",
        "model_type": "diagonal_mad_novelty",
        "win_size": WIN_SIZE,
        "step_size": STEP_SIZE,
        "n_features": n_feat,
        "feature_names": FEATURE_NAMES,
        "split_index": split_idx,
        "train_windows": int(len(X_train)),
        "test_windows": int(len(X_test)),
        "threshold_p99": thr_p99,
        "threshold_p995": thr_p995,
        "test_max_score": float(d_test.max()),
        "far_p99_pct": float(np.mean(d_test > thr_p99) * 100.0),
        "far_p995_pct": float(np.mean(d_test > thr_p995) * 100.0),
    }
    Path("models/model_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"Exported include/baseline_model.h & models/model_manifest.json | p99={thr_p99:.4f}")


if __name__ == "__main__":
    main()

```

### 2. `include/bare_metal_scorer.h`

```c
#ifndef BARE_METAL_SCORER_H
#define BARE_METAL_SCORER_H

#include <stddef.h>
#include <stdint.h>
#include "baseline_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float features[MODEL_NUM_FEATURES];
    float novelty_score;
    uint8_t is_anomaly;
} BareMetalResult;

void compute_axis_features(const float *x, size_t n, float *out_5);
void extract_window_features(
    const float *acc_x,
    const float *acc_y,
    const float *acc_z,
    size_t n,
    float *out_features
);
BareMetalResult score_window_bare_metal(
    const float *acc_x,
    const float *acc_y,
    const float *acc_z,
    size_t n
);

#ifdef __cplusplus
}
#endif

#endif

```

### 3. `src/bare_metal_scorer.c`

```c
#include "bare_metal_scorer.h"
#include <math.h>

void compute_axis_features(const float *x, size_t n, float *out_5) {
    if (n == 0 || x == 0 || out_5 == 0) {
        return;
    }

    double sum = 0.0;
    double sum_sq = 0.0;
    float min_v = x[0];
    float max_v = x[0];

    for (size_t i = 0; i < n; ++i) {
        float v = x[i];
        sum += (double)v;
        sum_sq += (double)v * (double)v;
        if (v < min_v) min_v = v;
        if (v > max_v) max_v = v;
    }

    double mean = sum / (double)n;
    double var_sum = 0.0;
    double m4_sum = 0.0;

    for (size_t i = 0; i < n; ++i) {
        double d = (double)x[i] - mean;
        double d2 = d * d;
        var_sum += d2;
        m4_sum += d2 * d2;
    }

    double sd = (n > 1) ? sqrt(var_sum / (double)(n - 1)) : 0.0;
    double rms = sqrt(sum_sq / (double)n);
    double p2p = (double)max_v - (double)min_v;
    double denom = pow(sd, 4.0) + 1e-12;
    double kurt = (m4_sum / (double)n) / denom;

    out_5[0] = (float)mean;
    out_5[1] = (float)sd;
    out_5[2] = (float)rms;
    out_5[3] = (float)p2p;
    out_5[4] = (float)kurt;
}

void extract_window_features(
    const float *acc_x,
    const float *acc_y,
    const float *acc_z,
    size_t n,
    float *out_features
) {
    static float mag[MODEL_WIN_SIZE];
    size_t limit = (n < MODEL_WIN_SIZE) ? n : MODEL_WIN_SIZE;

    for (size_t i = 0; i < limit; ++i) {
        double ax = (double)acc_x[i];
        double ay = (double)acc_y[i];
        double az = (double)acc_z[i];
        mag[i] = (float)sqrt(ax * ax + ay * ay + az * az);
    }

    compute_axis_features(acc_x, limit, &out_features[0]);
    compute_axis_features(acc_y, limit, &out_features[5]);
    compute_axis_features(acc_z, limit, &out_features[10]);
    compute_axis_features(mag, limit, &out_features[15]);
}

BareMetalResult score_window_bare_metal(
    const float *acc_x,
    const float *acc_y,
    const float *acc_z,
    size_t n
) {
    BareMetalResult res;
    extract_window_features(acc_x, acc_y, acc_z, n, res.features);

    double acc_z_sq = 0.0;
    for (size_t i = 0; i < MODEL_NUM_FEATURES; ++i) {
        double s = (double)MODEL_SCALE[i];
        if (s < 1e-9) s = 1.0;
        double z = ((double)res.features[i] - (double)MODEL_MEDIAN[i]) / s;
        acc_z_sq += z * z;
    }

    res.novelty_score = (float)sqrt(acc_z_sq / (double)MODEL_NUM_FEATURES);
    res.is_anomaly = (res.novelty_score > MODEL_THRESHOLD_P99) ? 1u : 0u;
    return res;
}

```

### 4. `src/main.cpp` (StickS3 Static-Buffer Scorer Skeleton)

```cpp
#include <Arduino.h>
#include <Wire.h>
#include "bare_metal_scorer.h"

static constexpr int I2C_SDA_PIN = 47;
static constexpr int I2C_SCL_PIN = 48;
static constexpr uint8_t BMI270_ADDR = 0x68;

static float win_x[MODEL_WIN_SIZE];
static float win_y[MODEL_WIN_SIZE];
static float win_z[MODEL_WIN_SIZE];
static size_t sample_count = 0;

static bool probe_bmi270() {
    Wire.beginTransmission(BMI270_ADDR);
    return Wire.endTransmission() == 0;
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 400000);
    Serial.printf("BMI270 probe (0x%02X): %s\n", BMI270_ADDR, probe_bmi270() ? "OK" : "FAIL");
    Serial.printf("Model loaded: win=%d step=%d feat=%d thr_p99=%.4f\n",
                  MODEL_WIN_SIZE, MODEL_STEP_SIZE, MODEL_NUM_FEATURES, MODEL_THRESHOLD_P99);
}

void loop() {
    // Replace with non-blocking BMI270 FIFO/register read; keep zero heap allocation here.
    if (sample_count < MODEL_WIN_SIZE) {
        win_x[sample_count] = 0.0f;
        win_y[sample_count] = 0.0f;
        win_z[sample_count] = 0.0f;
        ++sample_count;
    }

    if (sample_count == MODEL_WIN_SIZE) {
        BareMetalResult res = score_window_bare_metal(win_x, win_y, win_z, MODEL_WIN_SIZE);
        Serial.printf("score=%.4f anomaly=%u\n", res.novelty_score, res.is_anomaly);

        // Slide by MODEL_STEP_SIZE (128) for 50% overlap
        const size_t keep = MODEL_WIN_SIZE - MODEL_STEP_SIZE;
        memmove(win_x, win_x + MODEL_STEP_SIZE, keep * sizeof(float));
        memmove(win_y, win_y + MODEL_STEP_SIZE, keep * sizeof(float));
        memmove(win_z, win_z + MODEL_STEP_SIZE, keep * sizeof(float));
        sample_count = keep;
    }
    delay(2);
}

```

### 5. `test/parity_main.c` (Host `gcc` Parity Harness)

```c
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "bare_metal_scorer.h"

int main(void) {
    FILE *fp = fopen("models/test_windows_xyz.csv", "r");
    FILE *ref = fopen("models/d_test_ref.csv", "r");
    if (!fp || !ref) {
        perror("fopen");
        return 1;
    }

    char line[256];
    fgets(line, sizeof(line), fp); // skip header

    float ax[MODEL_WIN_SIZE], ay[MODEL_WIN_SIZE], az[MODEL_WIN_SIZE];
    int cur_win = 0, idx = 0;
    double max_err = 0.0;
    int compared = 0;

    int w;
    float x, y, z;
    while (fscanf(fp, "%d,%d,%f,%f,%f", &w, &idx, &x, &y, &z) == 5) {
        if (w != cur_win) {
            float d_ref = 0.0f;
            if (fscanf(ref, "%f", &d_ref) == 1) {
                BareMetalResult r = score_window_bare_metal(ax, ay, az, MODEL_WIN_SIZE);
                double err = fabs((double)r.novelty_score - (double)d_ref);
                if (err > max_err) max_err = err;
                ++compared;
            }
            cur_win = w;
        }
        if (idx >= 0 && idx < MODEL_WIN_SIZE) {
            ax[idx] = x;
            ay[idx] = y;
            az[idx] = z;
        }
    }
    float d_ref = 0.0f;
    if (fscanf(ref, "%f", &d_ref) == 1) {
        BareMetalResult r = score_window_bare_metal(ax, ay, az, MODEL_WIN_SIZE);
        double err = fabs((double)r.novelty_score - (double)d_ref);
        if (err > max_err) max_err = err;
        ++compared;
    }

    printf("Compared %d windows | max_abs_err=%.3e\n", compared, max_err);
    fclose(fp);
    fclose(ref);
    return 0;
}

```

## I. macOS Deployment Procedure

```bash
python3 scripts/train_export_baremetal.py
gcc -O3 -Iinclude test/parity_main.c src/bare_metal_scorer.c -lm -o parity_check
./parity_check
pio run
pio run -t upload
pio device monitor

```

## J. Compilation and Debugging

* **Expected result:** `parity_check` reports `max_abs_err` near float rounding ($\sim 10^{-5}$–$10^{-6}$); PlatformIO compiles with zero ML runtime dependencies.
* **Failure modes:** `BMI270 probe FAIL` (check I2C pull-ups/revision/bus sharing with ES8311), window size mismatch (`n != 256`), or uncalibrated LSB units causing threshold drift.

## K. Experimental Verification

* **Executed here:** Python training, `baseline_model.h` export, and metric verification on `data_example.csv` (`586` train / `250` test windows).
* **Not executed here:** `gcc` parity binary execution, PlatformIO build/upload, and physical M5Stack StickS3 bench validation.

## L. Research Implications

Establishes an auditable, deterministic normal-baseline feature/scoring contract before adding Wi-Fi/MQTT telemetry, display screens, or fault-labeled datasets.

## M. Patent and Publication Implications

Diagonal MAD-scaled novelty scoring is standard statistics; publication/IP claims require multi-condition fault benchmarks, latency/power measurements on hardware, and prior-art review.

## N. Limitations

* Trained on normal data only (false-negative rate on faults is unknown).
* Ignores cross-axis covariance (e.g., `AccZ`–`AccMag` coupling) and $\Delta t$ sampling jitter.
* `src/main.cpp` includes only an I2C probe and placeholder zeros—full BMI270 register/FIFO configuration is still required before live hardware scoring.