#include "../talos_i.h"

typedef enum {
    SettingsIndexHold,
    SettingsIndexNeighbours,
    SettingsIndexLogging,
    SettingsIndexSound,
    SettingsIndexVibro,
    SettingsIndexLed,
    SettingsIndexClearLog,
} SettingsIndex;

static const char* const on_off[] = {"OFF", "ON"};

static void settings_hold_cb(VariableItem* item) {
    TalosApp* app = variable_item_get_context(item);
    const uint8_t v = variable_item_get_current_value_index(item);
    app->settings.hold = v;
    variable_item_set_current_value_text(item, tls_hold_label(v));
}
static void settings_bool_cb(VariableItem* item) {
    TalosBoolRow* row = variable_item_get_context(item);
    const uint8_t v = variable_item_get_current_value_index(item);
    *row->field = (v != 0);
    variable_item_set_current_value_text(item, on_off[*row->field]);
}

static void add_bool_row(
    VariableItemList* list,
    TalosBoolRow* row,
    const char* label,
    bool* field,
    bool value) {
    row->field = field;
    VariableItem* item = variable_item_list_add(list, label, 2, settings_bool_cb, row);
    variable_item_set_current_value_index(item, value ? 1 : 0);
    variable_item_set_current_value_text(item, on_off[value ? 1 : 0]);
}

/* The clear row carries two values only so the module draws both arrows; the
 * enter handler owns the text, so moving away and back restores the offer. */
static void settings_clear_cb(VariableItem* item) {
    variable_item_set_current_value_text(item, "OK");
}

/* OK on "Clear keyring" wipes the CSV and reports back in the item's value
 * column, so the action confirms itself without a modal. */
static void settings_enter_cb(void* context, uint32_t index) {
    TalosApp* app = context;
    if(index != SettingsIndexClearLog) return;

    const bool removed = tls_store_log_clear();
    if(app->clear_log_item) {
        variable_item_set_current_value_text(app->clear_log_item, removed ? "Done" : "Empty");
    }
    notification_message(
        app->notifications, removed ? &sequence_success : &sequence_blink_blue_100);
}

void talos_scene_settings_on_enter(void* context) {
    TalosApp* app = context;
    VariableItemList* list = app->var_item_list;
    variable_item_list_reset(list);

    VariableItem* item;

    /* Seating a fob one-handed takes longer than touching a bare can to the
     * pads, so how long Talos keeps pulsing is the user's call. */
    item = variable_item_list_add(list, "Hold window", TlsHoldCount, settings_hold_cb, app);
    variable_item_set_current_value_index(item, app->settings.hold);
    variable_item_set_current_value_text(item, tls_hold_label(app->settings.hold));

    add_bool_row(list, &app->bool_rows[0], "Serial check", &app->settings.neighbours, app->settings.neighbours);
    add_bool_row(list, &app->bool_rows[1], "Log keys", &app->settings.logging, app->settings.logging);
    add_bool_row(list, &app->bool_rows[2], "Sound", &app->settings.sound, app->settings.sound);
    add_bool_row(list, &app->bool_rows[3], "Vibro", &app->settings.vibro, app->settings.vibro);
    add_bool_row(list, &app->bool_rows[4], "LED", &app->settings.led, app->settings.led);

    item = variable_item_list_add(list, "Clear keyring", 2, settings_clear_cb, app);
    variable_item_set_current_value_text(item, "OK");
    app->clear_log_item = item;

    variable_item_list_set_enter_callback(list, settings_enter_cb, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, TalosViewSettings);
}

bool talos_scene_settings_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void talos_scene_settings_on_exit(void* context) {
    TalosApp* app = context;
    variable_item_list_reset(app->var_item_list);
    app->clear_log_item = NULL; /* reset() freed the row it pointed at */
    tls_store_settings_save(&app->settings);
}
