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
