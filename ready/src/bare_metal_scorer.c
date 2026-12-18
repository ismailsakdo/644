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
