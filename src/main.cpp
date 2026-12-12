// GoldHEN 2.4+ PRX Plugin for PS4 FW 11.02
// Overrides kbm_ps4 mouse stick emulation across all buffered scePadRead frames
// Hotkeys: Ctrl + PageUp (Increase Sensitivity) | Ctrl + PageDown (Decrease Sensitivity)

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <Common.h>
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include <orbis/Pad.h>
#include <orbis/_types/keyboard.h>
#include "pc_translator.h"

#define INI_PATH "/data/GoldHEN/kbm_pc_raw.ini"
#define KBM_PATH "/data/GoldHEN/kbm_ps4.ini"
#define MOUSE_RIGHT_BTN 0x02

// GoldHEN Plugin Metadata
__attribute__((visibility("default"))) const char* g_pluginName = "kbm_pc_raw";
__attribute__((visibility("default"))) const char* g_pluginDesc = "1:1 PC Mouse Override for kbm_ps4 (Ctrl+PgUp/PgDn)";
__attribute__((visibility("default"))) const char* g_pluginAuth = "PS4 11.02 KBM PC Raw Studio";
__attribute__((visibility("default"))) uint32_t g_pluginVersion = 0x00000100;

// libSceMouse ABI data layout
typedef struct {
    uint64_t timestamp;
    uint8_t  connected;
    uint8_t  pad[3];
    uint32_t buttons;
    int32_t  xAxis;
    int32_t  yAxis;
    int32_t  wheel;
    int32_t  tilt;
    uint8_t  reserve[8];
} RawMouseData;

typedef int32_t (*scePadRead_t)(int32_t handle, OrbisPadData* data, int32_t count);
typedef int32_t (*scePadReadState_t)(int32_t handle, OrbisPadData* data);
typedef int32_t (*sceMouseInit_t)(void);
typedef int32_t (*sceMouseOpen_t)(int32_t userId, int32_t type, int32_t index, void* param);
typedef int32_t (*sceMouseRead_t)(int32_t handle, RawMouseData* data, int32_t count);
typedef int32_t (*sceKeyboardInit_t)(void);
typedef int32_t (*sceKeyboardOpen_t)(int32_t userId, int32_t type, int32_t index, void* param);
typedef int32_t (*sceKeyboardReadState_t)(int32_t handle, OrbisKeyboardData* data);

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

static PcMouseState g_state = {0.0f, 0.0f, 0.0f, 0.0f, 0};
static int32_t g_mouse_handle = -1;
static int32_t g_kb_handle = -1;
static uint64_t g_last_hid_retry_us = 0;
static int g_pgup_prev = 0;
static int g_pgdn_prev = 0;
static int g_pad_hooks_installed = 0;

static Detour g_detour_pad_read;
static Detour g_detour_pad_read_state;

static sceMouseInit_t g_sceMouseInit = NULL;
static sceMouseOpen_t g_sceMouseOpen = NULL;
static sceMouseRead_t g_sceMouseRead = NULL;
static sceKeyboardInit_t g_sceKeyboardInit = NULL;
static sceKeyboardOpen_t g_sceKeyboardOpen = NULL;
static sceKeyboardReadState_t g_sceKeyboardReadState = NULL;

static void send_toast(const char* fmt, ...) {
    OrbisNotificationRequest req;
    memset(&req, 0, sizeof(req));
    req.type = NotificationRequest;
    req.targetId = -1;
    req.useIconImageUri = 1;
    snprintf(req.iconUri, sizeof(req.iconUri), "cxml://psnotification/tex_icon_system");
    va_list args;
    va_start(args, fmt);
    vsnprintf(req.message, sizeof(req.message), fmt, args);
    va_end(args);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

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

static void init_hid_devices(uint64_t now_us) {
    if (g_mouse_handle >= 0 && g_kb_handle >= 0) return;
    if (g_last_hid_retry_us != 0 && (now_us - g_last_hid_retry_us) < 2000000ULL) return;
    g_last_hid_retry_us = now_us;

    if (g_mouse_handle < 0) {
        if (!g_sceMouseRead) {
            sceSysmoduleLoadModule(ORBIS_SYSMODULE_MOUSE);
            int mod = 0;
            sys_dynlib_load_prx("libSceMouse.sprx", &mod);
            if (mod > 0) {
                sys_dynlib_dlsym(mod, "sceMouseInit", (void*)&g_sceMouseInit);
                sys_dynlib_dlsym(mod, "sceMouseOpen", (void*)&g_sceMouseOpen);
                sys_dynlib_dlsym(mod, "sceMouseRead", (void*)&g_sceMouseRead);
            }
        }
        if (g_sceMouseInit && g_sceMouseOpen) {
            g_sceMouseInit();
            g_mouse_handle = g_sceMouseOpen(0xFF, 0, 0, NULL);
        }
    }

    if (g_kb_handle < 0) {
        if (!g_sceKeyboardReadState) {
            sceSysmoduleLoadModule(ORBIS_SYSMODULE_KEYBOARD);
            int mod = 0;
            sys_dynlib_load_prx("libSceKeyboard.sprx", &mod);
            if (mod > 0) {
                sys_dynlib_dlsym(mod, "sceKeyboardInit", (void*)&g_sceKeyboardInit);
                sys_dynlib_dlsym(mod, "sceKeyboardOpen", (void*)&g_sceKeyboardOpen);
                sys_dynlib_dlsym(mod, "sceKeyboardReadState", (void*)&g_sceKeyboardReadState);
            }
        }
        if (g_sceKeyboardInit && g_sceKeyboardOpen) {
            g_sceKeyboardInit();
            g_kb_handle = g_sceKeyboardOpen(0xFF, 0, 0, NULL);
        }
    }
}

static void poll_sensitivity_hotkeys(void) {
    if (g_kb_handle < 0 || !g_sceKeyboardReadState) return;

    OrbisKeyboardData kb_data;
    memset(&kb_data, 0, sizeof(kb_data));
    if (g_sceKeyboardReadState(g_kb_handle, &kb_data) < 0) return;

    int ctrl_held = (kb_data.mods & (ORBIS_KEYBOARD_MOD_LEFT_CTRL | ORBIS_KEYBOARD_MOD_RIGHT_CTRL)) != 0;
    int pgup_now = 0;
    int pgdn_now = 0;
    int nkeys = kb_data.nkeys;
    if (nkeys > 32) nkeys = 32;

    for (int i = 0; i < nkeys; i++) {
        if (kb_data.keycodes[i] == ORBIS_KEYBOARD_KEY_PGUP) pgup_now = 1;
        if (kb_data.keycodes[i] == ORBIS_KEYBOARD_KEY_PGDOWN) pgdn_now = 1;
    }

    if (ctrl_held && pgup_now && !g_pgup_prev) {
        g_cfg.sensitivity = pc_clampf(g_cfg.sensitivity + g_cfg.hotkey_step, 0.10f, 8.00f);
        if (g_cfg.show_notify) send_toast("PC Mouse Sens: %.2fx", g_cfg.sensitivity);
        if (g_cfg.save_on_hotkey) save_config_ini();
    }
    if (ctrl_held && pgdn_now && !g_pgdn_prev) {
        g_cfg.sensitivity = pc_clampf(g_cfg.sensitivity - g_cfg.hotkey_step, 0.10f, 8.00f);
        if (g_cfg.show_notify) send_toast("PC Mouse Sens: %.2fx", g_cfg.sensitivity);
        if (g_cfg.save_on_hotkey) save_config_ini();
    }

    g_pgup_prev = pgup_now;
    g_pgdn_prev = pgdn_now;
}

static void apply_pc_mouse_override(OrbisPadData* pads, int num_samples) {
    if (!pads || num_samples <= 0) return;

    uint64_t now_us = sceKernelGetProcessTime();
    init_hid_devices(now_us);
    poll_sensitivity_hotkeys();

    if (g_cfg.override_kbm_ps4) {
        for (int i = 0; i < num_samples; i++) {
            // Neutralize kbm_ps4's right-stick analog emulation across all buffered samples
            pads[i].rightStick.x = 128;
            pads[i].rightStick.y = 128;
        }
    }

    if (g_mouse_handle < 0 || !g_sceMouseRead) return;

    RawMouseData m_data[8];
    int32_t m_count = g_sceMouseRead(g_mouse_handle, m_data, 8);
    int32_t total_dx = 0;
    int32_t total_dy = 0;
    int is_ads = 0;

    for (int32_t i = 0; i < m_count; i++) {
        total_dx += m_data[i].xAxis;
        total_dy += m_data[i].yAxis;
        if (m_data[i].buttons & MOUSE_RIGHT_BTN) {
            is_ads = 1;
        }
    }

    uint8_t sx = 128, sy = 128;
    pc_mouse_translate(total_dx, total_dy, is_ads, now_us, &g_cfg, &g_state, &sx, &sy);

    if (total_dx != 0 || total_dy != 0 || g_cfg.override_kbm_ps4) {
        for (int i = 0; i < num_samples; i++) {
            pads[i].rightStick.x = sx;
            pads[i].rightStick.y = sy;
        }
    }
}

static int32_t hook_scePadReadState(int32_t handle, OrbisPadData* data) {
    int32_t ret = Detour_Stub(&g_detour_pad_read_state, scePadReadState_t, handle, data);
    if (ret == 0 && data != NULL) {
        apply_pc_mouse_override(data, 1);
    }
    return ret;
}

static int32_t hook_scePadRead(int32_t handle, OrbisPadData* data, int32_t count) {
    int32_t ret = Detour_Stub(&g_detour_pad_read, scePadRead_t, handle, data, count);
    if (ret > 0 && data != NULL) {
        apply_pc_mouse_override(data, ret);
    }
    return ret;
}

extern "C" __attribute__((visibility("default"))) int32_t plugin_load(int32_t argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    load_config_ini();

    int pad_mod = 0;
    void* addr_pad_read = NULL;
    void* addr_pad_read_state = NULL;
    sys_dynlib_load_prx("libScePad.sprx", &pad_mod);

    if (pad_mod > 0) {
        sys_dynlib_dlsym(pad_mod, "scePadRead", &addr_pad_read);
        sys_dynlib_dlsym(pad_mod, "scePadReadState", &addr_pad_read_state);
    }

    if (addr_pad_read) {
        Detour_Construct(&g_detour_pad_read, DetourMode_x64);
        Detour_DetourFunction(&g_detour_pad_read, (uint64_t)addr_pad_read, (void*)hook_scePadRead);
        g_pad_hooks_installed |= 1;
    }
    if (addr_pad_read_state) {
        Detour_Construct(&g_detour_pad_read_state, DetourMode_x64);
        Detour_DetourFunction(&g_detour_pad_read_state, (uint64_t)addr_pad_read_state, (void*)hook_scePadReadState);
        g_pad_hooks_installed |= 2;
    }

    send_toast("kbm_pc_raw (FW 11.02) | Sens: %.2fx", g_cfg.sensitivity);
    return 0;
}

extern "C" __attribute__((visibility("default"))) int32_t plugin_unload(int32_t argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    if (g_pad_hooks_installed & 1) Detour_Destroy(&g_detour_pad_read);
    if (g_pad_hooks_installed & 2) Detour_Destroy(&g_detour_pad_read_state);
    g_pad_hooks_installed = 0;
    return 0;
}

extern "C" __attribute__((weak)) __attribute__((visibility("hidden"))) int32_t module_start(int64_t argc, const void* args) {
    (void)argc;
    (void)args;
    return 0;
}

extern "C" __attribute__((weak)) __attribute__((visibility("hidden"))) int32_t module_stop(int64_t argc, const void* args) {
    (void)argc;
    (void)args;
    return 0;
}
