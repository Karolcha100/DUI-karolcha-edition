/* HUD tweaks for WarGame3.exe build 131544, loaded as a version.dll proxy.
 * This is the single translation unit: headers contain private implementations.
 * Keep shared infrastructure before features; the installation order below also
 * preserves patch transactions and feature lifecycle dependencies.
 */
#include "runtime.h"
#include "event_queue.h"
static void events_config(const char *path);
#include "config.h"
#include "version_proxy.h"
#include "patch.h"
#include "game_api.h"

#include "morale.h"
#include "income.h"
#include "airport.h"
#include "los.h"
#include "panel.h"
#include "panel_lifecycle.h"
#include "weapon_icons.h"
#include "events.h"
#include "rail.h"
#include "minimap.h"
#include "labels.h"

static void install_game_features(void)
{
    patch_begin("morale"); install_morale(); patch_commit();
    patch_begin("decimal points/income"); install_income(); patch_commit();
    patch_begin("airport"); install_airport();
    if (!patch_commit()) g_countdown = 0;
    patch_begin("panel destructor"); install_panel_dtor();
    if (!patch_commit()) g_panel_dtor_ok = 0;
    patch_begin("weapon icons"); install_weapon_icons();
    if (!patch_commit()) g_weapon_icons = 0;
    patch_begin("LOS"); install_los();
    if (!patch_commit()) g_los_overlay = 0;
    patch_begin("panel"); install_panel_redraw();
    if (!patch_commit()) { g_panel_redraw = 0; g_wb_actions_enabled = 0; }
    if (g_wb_actions_enabled && !g_panel_dtor_ok) {
        g_wb_actions_enabled = 0;   /* click bindings could outlive the panel */
        log_s("wgmod: panel clicks disabled (no panel destructor hook)\n");
    }
    /* Check minimap Draw before events patches its flare pulse branch. */
    patch_begin("minimap"); install_minimap(); patch_commit();
    patch_begin("rail/events"); install_rail();
    if (!patch_commit()) { g_rail_redraw = 0; g_events_active = 0; g_rh_input_ok = 0; }
    if (g_wb_actions_enabled && !g_rh_input_ok) {
        /* The weapon/supply cells take their clicks from the root input hook. Without it they would be dead and
         * let the click through to the battlefield: hand the panel's input back to the game's own buttons. */
        g_wb_actions_enabled = 0;
        log_s("wgmod: panel clicks disabled (no root input hook)\n");
    }
    patch_begin("labels"); install_labels();
    if (!patch_commit()) g_label_redesign = 0;
}

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved)
{
    (void)reserved;
    if (reason == 1 /*DLL_PROCESS_ATTACH*/) {
        DisableThreadLibraryCalls(self);
        load_config(self);
        if (!load_real_version()) return 0;
        if (!validate_game_image()) {
            log_s("wgmod: unsupported executable image; proxy only, no game hooks\n");
            return 1;
        }
        install_game_features();
    }
    return 1;
}
