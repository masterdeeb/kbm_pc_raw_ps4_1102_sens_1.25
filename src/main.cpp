// GoldHEN 2.4+ PRX Plugin for PS4 FW 11.02
// Overrides kbm_ps4 mouse stick emulation across all buffered scePadRead frames
// Hotkeys: Ctrl + PageUp (Increase Sensitivity) | Ctrl + PageDown (Decrease Sensitivity)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/Mouse.h>
#include <orbis/Sysmodule.h>
#include <GoldHEN/Common.h>
#include <GoldHEN/Detour.h>
#include "pc_translator.h"

#define INI_PATH "/data/GoldHEN/kbm_pc_raw.ini"
#define KBM_PATH "/data/GoldHEN/kbm_ps4.ini"

// USB HID Keycodes for Ctrl + PageUp / PageDown
#define HID_KEY_PAGE_UP    0x4B
#define HID_KEY_PAGE_DOWN  0x4E
#define HID_MOD_LEFT_CTRL  0x01
#define HID_MOD_RIGHT_CTRL 0x10
#define MOUSE_RIGHT_BTN    0x02

typedef struct {
    uint64_t timestamp;
    uint32_t modifierKey;
    uint8_t  keyCode[6];
    uint8_t  reserved[2];
} OrbisKeyboardData;

extern "C" {
    int sceKeyboardInit(void);
    int sceKeyboardOpen(int userId, int type, int index, void* param);
    int sceKeyboardRead(int handle, OrbisKeyboardData* data, int num);
}

static PcMouseConfig g_cfg = {
    1.25f,   // sensitivity
    0.75f, // ads_multiplier
    0.10f,   // hotkey_step
    0.13f,   // anti_deadzone
    2.05f,   // curve_inversion
    1.00f,   // yx_ratio
    800.0f, // dpi_reference
    1.00f,   // max_turn_boost
    0, // axial_deadzone
    0.0f,  // smoothing_ms
    1, // override_kbm_ps4
    1, // show_notify
    1  // save_on_hotkey
};

static PcMouseState g_state = {0};
static int g_mouse_handle = -1;
static int g_kb_handle = -1;
static int g_pgup_prev = 0;
static int g_pgdn_prev = 0;

static Detour g_detour_pad_read;
static Detour g_detour_pad_read_state;

typedef int (*scePadRead_t)(int handle, OrbisPadData* data, int num);
typedef int (*scePadReadState_t)(int handle, OrbisPadData* data);

static void save_config_ini(void) {
    FILE* f = fopen(INI_PATH, "w");
    if (!f) return;
    fprintf(f, "[kbm_pc_raw]\n");
    fprintf(f, "sensitivity=%.2f\n", g_cfg.sensitivity);
    fprintf(f, "ads_multiplier=%.2f\n", g_cfg.ads_multiplier);
    fprintf(f, "hotkey_step=%.2f\n", g_cfg.hotkey_step);
    fprintf(f, "anti_deadzone=%.2f\n", g_cfg.anti_deadzone);
    fprintf(f, "curve_inversion=%.2f\n", g_cfg.curve_inversion);
    fprintf(f, "yx_ratio=%.2f\n", g_cfg.yx_ratio);
    fprintf(f, "dpi_reference=%.0f\n", g_cfg.dpi_reference);
    fprintf(f, "max_turn_boost=%.2f\n", g_cfg.max_turn_boost);
    fprintf(f, "axial_deadzone=%d\n", g_cfg.axial_deadzone);
    fprintf(f, "smoothing_ms=%.1f\n", g_cfg.smoothing_ms);
    fprintf(f, "override_kbm_ps4=%d\n", g_cfg.override_kbm_ps4);
    fprintf(f, "show_notify=%d\n", g_cfg.show_notify);
    fprintf(f, "save_on_hotkey=%d\n", g_cfg.save_on_hotkey);
    fclose(f);
}

static void load_config_ini(void) {
    FILE* f = fopen(INI_PATH, "r");
    if (!f) {
        save_config_ini();
        return;
    }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "sensitivity=%f", &g_cfg.sensitivity) == 1) continue;
        if (sscanf(line, "ads_multiplier=%f", &g_cfg.ads_multiplier) == 1) continue;
        if (sscanf(line, "hotkey_step=%f", &g_cfg.hotkey_step) == 1) continue;
        if (sscanf(line, "anti_deadzone=%f", &g_cfg.anti_deadzone) == 1) continue;
        if (sscanf(line, "curve_inversion=%f", &g_cfg.curve_inversion) == 1) continue;
        if (sscanf(line, "yx_ratio=%f", &g_cfg.yx_ratio) == 1) continue;
        if (sscanf(line, "dpi_reference=%f", &g_cfg.dpi_reference) == 1) continue;
        if (sscanf(line, "max_turn_boost=%f", &g_cfg.max_turn_boost) == 1) continue;
        if (sscanf(line, "axial_deadzone=%d", &g_cfg.axial_deadzone) == 1) continue;
        if (sscanf(line, "smoothing_ms=%f", &g_cfg.smoothing_ms) == 1) continue;
        if (sscanf(line, "override_kbm_ps4=%d", &g_cfg.override_kbm_ps4) == 1) continue;
        if (sscanf(line, "show_notify=%d", &g_cfg.show_notify) == 1) continue;
        if (sscanf(line, "save_on_hotkey=%d", &g_cfg.save_on_hotkey) == 1) continue;
    }
    fclose(f);
}

static void init_hid_devices(void) {
    if (g_mouse_handle < 0) {
        sceSysmoduleLoadModule(ORBIS_SYSMODULE_MOUSE);
        sceMouseInit();
        g_mouse_handle = sceMouseOpen(0xFF, 0, 0, NULL);
    }
    if (g_kb_handle < 0) {
        sceSysmoduleLoadModule(0x00A1); // libSceKeyboard
        sceKeyboardInit();
        g_kb_handle = sceKeyboardOpen(0xFF, 0, 0, NULL);
    }
}

static void poll_sensitivity_hotkeys(void) {
    if (g_kb_handle < 0) return;

    OrbisKeyboardData kb_data[4];
    int count = sceKeyboardRead(g_kb_handle, kb_data, 4);
    if (count <= 0) return;

    const OrbisKeyboardData* latest = &kb_data[count - 1];
    int ctrl_held = (latest->modifierKey & (HID_MOD_LEFT_CTRL | HID_MOD_RIGHT_CTRL)) != 0;
    int pgup_now = 0;
    int pgdn_now = 0;

    for (int i = 0; i < 6; i++) {
        if (latest->keyCode[i] == HID_KEY_PAGE_UP) pgup_now = 1;
        if (latest->keyCode[i] == HID_KEY_PAGE_DOWN) pgdn_now = 1;
    }

    if (ctrl_held && pgup_now && !g_pgup_prev) {
        g_cfg.sensitivity = pc_clampf(g_cfg.sensitivity + g_cfg.hotkey_step, 0.10f, 8.00f);
        if (g_cfg.show_notify) Notify("PC Mouse Sens: %.2fx", g_cfg.sensitivity);
        if (g_cfg.save_on_hotkey) save_config_ini();
    }
    if (ctrl_held && pgdn_now && !g_pgdn_prev) {
        g_cfg.sensitivity = pc_clampf(g_cfg.sensitivity - g_cfg.hotkey_step, 0.10f, 8.00f);
        if (g_cfg.show_notify) Notify("PC Mouse Sens: %.2fx", g_cfg.sensitivity);
        if (g_cfg.save_on_hotkey) save_config_ini();
    }

    g_pgup_prev = pgup_now;
    g_pgdn_prev = pgdn_now;
}

static void apply_pc_mouse_override(OrbisPadData* pads, int num_samples) {
    if (!pads || num_samples <= 0) return;

    init_hid_devices();
    poll_sensitivity_hotkeys();

    if (g_cfg.override_kbm_ps4) {
        for (int i = 0; i < num_samples; i++) {
            // Neutralize kbm_ps4's right-stick analog emulation across all buffered samples
            pads[i].rightStick.x = 128;
            pads[i].rightStick.y = 128;
        }
    }

    if (g_mouse_handle < 0) return;

    OrbisMouseData m_data[8];
    int m_count = sceMouseRead(g_mouse_handle, m_data, 8);
    int32_t total_dx = 0;
    int32_t total_dy = 0;
    int is_ads = 0;

    for (int i = 0; i < m_count; i++) {
        total_dx += m_data[i].xAxis;
        total_dy += m_data[i].yAxis;
        if (m_data[i].buttons & MOUSE_RIGHT_BTN) {
            is_ads = 1;
        }
    }

    uint8_t sx = 128, sy = 128;
    uint64_t now_us = sceKernelGetProcessTime();
    pc_mouse_translate(total_dx, total_dy, is_ads, now_us, &g_cfg, &g_state, &sx, &sy);

    if (total_dx != 0 || total_dy != 0 || g_cfg.override_kbm_ps4) {
        for (int i = 0; i < num_samples; i++) {
            pads[i].rightStick.x = sx;
            pads[i].rightStick.y = sy;
        }
    }
}

static int hook_scePadReadState(int handle, OrbisPadData* data) {
    scePadReadState_t orig = (scePadReadState_t)g_detour_pad_read_state.GetStub();
    int ret = orig(handle, data);
    if (ret == 0 && data != NULL) {
        apply_pc_mouse_override(data, 1);
    }
    return ret;
}

static int hook_scePadRead(int handle, OrbisPadData* data, int num) {
    scePadRead_t orig = (scePadRead_t)g_detour_pad_read.GetStub();
    int ret = orig(handle, data, num);
    if (ret > 0 && data != NULL) {
        apply_pc_mouse_override(data, ret);
    }
    return ret;
}

extern "C" int32_t module_start(size_t argc, const void* args) {
    load_config_ini();
    g_detour_pad_read.DetourFunction((uintptr_t)scePadRead, (void*)hook_scePadRead);
    g_detour_pad_read_state.DetourFunction((uintptr_t)scePadReadState, (void*)hook_scePadReadState);
    Notify("kbm_pc_raw (FW 11.02) | Sens: %.2fx", g_cfg.sensitivity);
    return 0;
}

extern "C" int32_t module_stop(size_t argc, const void* args) {
    g_detour_pad_read.RestoreFunction();
    g_detour_pad_read_state.RestoreFunction();
    return 0;
}
