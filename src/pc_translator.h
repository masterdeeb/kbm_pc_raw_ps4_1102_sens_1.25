#pragma once
#include <math.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float sensitivity;       // Default: 1.25x (Ctrl + PgUp / PgDn)
    float ads_multiplier;    // Default: 0.75x (Right-Click ADS scale)
    float hotkey_step;       // Default: 0.10x per keypress
    float anti_deadzone;     // Default: 0.13 (skips game inner deadzone)
    float curve_inversion;   // Default: 2.05 (inverts game analog stick curve)
    float yx_ratio;          // Default: 1.00
    float dpi_reference;     // Reference DPI: 800
    float max_turn_boost;    // Turn ceiling scalar: 1.00
    int   axial_deadzone;    // 0 = circular, 1 = axial (0)
    float smoothing_ms;      // 0 = pure 1:1 raw (0.0)
    int   override_kbm_ps4;  // 1 = nullify kbm_ps4 right-stick output (1)
    int   show_notify;       // 1 = GoldHEN toast on Ctrl+PgUp/PgDn (1)
    int   save_on_hotkey;    // 1 = persist INI on sensitivity change (1)
} PcMouseConfig;

typedef struct {
    float accum_x;
    float accum_y;
    float smooth_vx;
    float smooth_vy;
    uint64_t last_tick_us;
} PcMouseState;

static inline float pc_clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/**
 * Translates raw USB mouse deltas (dx, dy) into compensated PS4 right-stick
 * byte values (0..255, center 128) producing 1:1 PC-like camera tracking
 * with sub-pixel remainder preservation.
 */
static inline void pc_mouse_translate(
    int32_t raw_dx,
    int32_t raw_dy,
    int is_ads_held,
    uint64_t now_us,
    const PcMouseConfig* cfg,
    PcMouseState* st,
    uint8_t* out_stick_x,
    uint8_t* out_stick_y
) {
    float dt_ms = 8.0f;
    if (st->last_tick_us > 0 && now_us > st->last_tick_us) {
        dt_ms = pc_clampf((float)(now_us - st->last_tick_us) / 1000.0f, 1.0f, 50.0f);
    }
    st->last_tick_us = now_us;

    float active_sens = cfg->sensitivity * (is_ads_held ? pc_clampf(cfg->ads_multiplier, 0.20f, 2.00f) : 1.0f);

    // Carry sub-pixel micro-deltas across frames for slow PC-like tracking
    float total_dx = (float)raw_dx * active_sens + st->accum_x;
    float total_dy = (float)raw_dy * active_sens * cfg->yx_ratio + st->accum_y;

    if (raw_dx == 0 && raw_dy == 0) {
        st->accum_x *= 0.35f;
        st->accum_y *= 0.35f;
        st->smooth_vx *= 0.25f;
        st->smooth_vy *= 0.25f;
        if (fabsf(st->accum_x) < 0.05f && fabsf(st->accum_y) < 0.05f &&
            fabsf(st->smooth_vx) < 0.01f && fabsf(st->smooth_vy) < 0.01f) {
            st->accum_x = 0.0f;
            st->accum_y = 0.0f;
            *out_stick_x = 128;
            *out_stick_y = 128;
            return;
        }
    } else {
        st->accum_x = total_dx * 0.12f;
        st->accum_y = total_dy * 0.12f;
    }

    float dpi_scale = 800.0f / pc_clampf(cfg->dpi_reference, 200.0f, 16000.0f);
    float vx = (total_dx * dpi_scale) / (dt_ms * 0.65f);
    float vy = (total_dy * dpi_scale) / (dt_ms * 0.65f);

    if (cfg->smoothing_ms > 0.5f) {
        float alpha = pc_clampf(dt_ms / (dt_ms + cfg->smoothing_ms), 0.1f, 1.0f);
        st->smooth_vx += (vx - st->smooth_vx) * alpha;
        st->smooth_vy += (vy - st->smooth_vy) * alpha;
        vx = st->smooth_vx;
        vy = st->smooth_vy;
    }

    float raw_mag = sqrtf(vx * vx + vy * vy);
    if (raw_mag < 0.0001f) {
        *out_stick_x = 128;
        *out_stick_y = 128;
        return;
    }

    float norm_input = pc_clampf((raw_mag * cfg->max_turn_boost) / 28.0f, 0.0f, 1.0f);
    float inv_exp = 1.0f / pc_clampf(cfg->curve_inversion, 1.0f, 3.0f);
    float shaped_mag = powf(norm_input, inv_exp);

    float adz = pc_clampf(cfg->anti_deadzone, 0.0f, 0.45f);
    float out_mag = pc_clampf(adz + (1.0f - adz) * shaped_mag, 0.0f, 1.0f);

    float nx = (vx / raw_mag) * out_mag;
    float ny = (vy / raw_mag) * out_mag;

    if (cfg->axial_deadzone) {
        float ax_thresh = adz * 0.35f;
        if (fabsf(vx) > 0.0001f) {
            float sx = (vx > 0.0f) ? 1.0f : -1.0f;
            nx = sx * pc_clampf(ax_thresh + (1.0f - ax_thresh) * fabsf(nx), 0.0f, 1.0f);
        }
        if (fabsf(vy) > 0.0001f) {
            float sy = (vy > 0.0f) ? 1.0f : -1.0f;
            ny = sy * pc_clampf(ax_thresh + (1.0f - ax_thresh) * fabsf(ny), 0.0f, 1.0f);
        }
    }

    int ix = (int)lroundf(128.0f + nx * 127.0f);
    int iy = (int)lroundf(128.0f + ny * 127.0f);

    *out_stick_x = (uint8_t)pc_clampf((float)ix, 0.0f, 255.0f);
    *out_stick_y = (uint8_t)pc_clampf((float)iy, 0.0f, 255.0f);
}

#ifdef __cplusplus
}
#endif
