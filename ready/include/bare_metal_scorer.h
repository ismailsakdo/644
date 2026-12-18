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
