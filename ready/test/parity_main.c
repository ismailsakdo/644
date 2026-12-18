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
