#include "../momentum_app.h"

enum VarItemListIndex {
    VarItemListIndexSubghzFreqs,
    VarItemListIndexRadioBudget,
    VarItemListIndexGpioPins,
    VarItemListIndexFileNamingPrefix,
};

void momentum_app_scene_protocols_var_item_list_callback(void* context, uint32_t index) {
    MomentumApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static void momentum_app_scene_protocols_file_naming_prefix_changed(VariableItem* item) {
    MomentumApp* app = variable_item_get_context(item);
    bool value = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, value ? "After" : "Before");
    momentum_settings.file_naming_prefix_after = value;
    app->save_settings = true;
}

static void momentum_app_scene_protocols_show_radio_budget(MomentumApp* app) {
    FuriString* text = furi_string_alloc();

    FuriHalSubGhzBandStatus band;
    for(size_t i = 0; furi_hal_subghz_policy_get_band(i, &band); i++) {
        if(band.wait_ms) {
            furi_string_cat_printf(
                text, "%s: wait %lu min\n", band.name, (band.wait_ms + 59999) / 60000);
        } else {
            furi_string_cat_printf(
                text,
                "%s: %lu/%lu s\n",
                band.name,
                band.remaining_ms / 1000,
                band.budget_ms / 1000);
        }
    }

    uint32_t frequency = 0;
    const SubGhzTx refusal = furi_hal_subghz_policy_get_last_refusal(&frequency);
    // Short enough for one line: a fourth line of text would run under the OK button
    const char* reason = NULL;
    switch(refusal) {
    case SubGhzTxAllowed:
        break;
    case SubGhzTxBlockedBudget:
        reason = "no airtime";
        break;
    case SubGhzTxBlockedExternal:
        reason = "external";
        break;
    case SubGhzTxBlockedDynamic:
        reason = "rolling code";
        break;
    case SubGhzTxBlockedEdge:
        reason = "band edge";
        break;
    default:
        reason = "outside EU";
        break;
    }
    if(!reason) {
        furi_string_cat_str(text, "Nothing refused");
    } else if(frequency) {
        furi_string_cat_printf(
            text,
            "Refused %lu.%02lu: %s",
            frequency / 1000000,
            (frequency % 1000000) / 10000,
            reason);
    } else {
        furi_string_cat_printf(text, "Refused: %s", reason);
    }

    DialogMessage* msg = dialog_message_alloc();
    dialog_message_set_header(msg, "Radio Budget (EU, 1 h)", 64, 2, AlignCenter, AlignTop);
    dialog_message_set_buttons(msg, NULL, "OK", NULL);
    dialog_message_set_text(msg, furi_string_get_cstr(text), 2, 15, AlignLeft, AlignTop);
    dialog_message_show(app->dialogs, msg);
    dialog_message_free(msg);
    furi_string_free(text);
}

void momentum_app_scene_protocols_on_enter(void* context) {
    MomentumApp* app = context;
    VariableItemList* var_item_list = app->var_item_list;
    VariableItem* item;

    item = variable_item_list_add(var_item_list, "SubGHz Freqs", 0, NULL, app);
    variable_item_set_current_value_text(item, ">");

    item = variable_item_list_add(var_item_list, "Radio Budget", 0, NULL, app);
    variable_item_set_current_value_text(item, ">");

    item = variable_item_list_add(var_item_list, "GPIO Pins", 0, NULL, app);
    variable_item_set_current_value_text(item, ">");

    item = variable_item_list_add(
        var_item_list,
        "File Naming Prefix",
        2,
        momentum_app_scene_protocols_file_naming_prefix_changed,
        app);
    variable_item_set_current_value_index(item, momentum_settings.file_naming_prefix_after);
    variable_item_set_current_value_text(
        item, momentum_settings.file_naming_prefix_after ? "After" : "Before");

    variable_item_list_set_enter_callback(
        var_item_list, momentum_app_scene_protocols_var_item_list_callback, app);

    variable_item_list_set_selected_item(
        var_item_list,
        scene_manager_get_scene_state(app->scene_manager, MomentumAppSceneProtocols));

    view_dispatcher_switch_to_view(app->view_dispatcher, MomentumAppViewVarItemList);
}

bool momentum_app_scene_protocols_on_event(void* context, SceneManagerEvent event) {
    MomentumApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, MomentumAppSceneProtocols, event.event);
        consumed = true;
        switch(event.event) {
        case VarItemListIndexSubghzFreqs:
            scene_manager_set_scene_state(app->scene_manager, MomentumAppSceneProtocolsFreqs, 0);
            scene_manager_next_scene(app->scene_manager, MomentumAppSceneProtocolsFreqs);
            break;
        case VarItemListIndexRadioBudget:
            momentum_app_scene_protocols_show_radio_budget(app);
            break;
        case VarItemListIndexGpioPins:
            scene_manager_set_scene_state(app->scene_manager, MomentumAppSceneProtocolsGpio, 0);
            scene_manager_next_scene(app->scene_manager, MomentumAppSceneProtocolsGpio);
            break;
        default:
            break;
        }
    }

    return consumed;
}

void momentum_app_scene_protocols_on_exit(void* context) {
    MomentumApp* app = context;
    variable_item_list_reset(app->var_item_list);
}
