#include <furi.h>
#include <gui/gui.h>
#include "mystery_flip_icons.h"
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/text_input.h>
// #include <common/infrared_common_i.h>
#include "infrared_signal.h"
#include <infrared.h>
#include <infrared_worker.h>
#include <infrared_transmit.h>

#define TAG "mystery_flip_app"
void message(char* message) {
    FURI_LOG_D(TAG, message);
    furi_delay_ms(10);
}

typedef enum {
    MysteryFlipGameVerionGold,
    MysteryFlipGameVerionSilver,
    MysteryFlipGameVerionCrystal,
    // TODO: Support for Pokémon Pikachu 2 GS
    MysteryFlipGameVersionCount,
} MysteryFlipGameVerion;

typedef enum {
    MysteryFlipGameRegionUSA,
    MysteryFlipGameRegionESP,
    MysteryFlipGameRegionITA,
    MysteryFlipGameRegionFRA,
    MysteryFlipGameRegionGER,
    MysteryFlipGameRegionCount,
} MysteryFlipGameRegion;

static const char* MysteryFlipGameRegionText[] = {
    "USA",
    "ESP",
    "ITA",
    "FRA",
    "GER",
};

static const char* MysteryFlipGameVersionText[] = {
    "Gold",
    "Silver",
    "Crystal",
};

// TODO: Figure out how to use a data format like this.
// static MysteryFlipConfigParamValue mf_param_region[] = {
//     {.value = MysterFlipGameRegionUSA, .str = "USA", .hex_value = 0x90},
//     {.value = MysterFlipGameRegionESP, .str = "ESP", .hex_value = 0x96},
//     {.value = MysterFlipGameRegionITA, .str = "ITA", .hex_value = 0x99},
//     {.value = MysterFlipGameRegionFRA, .str = "FRA", .hex_value = 0x9A},
//     {.value = MysterFlipGameRegionGER, .str = "GER", .hex_value = 0x9F},
// };

// static MysterFlipConfigParamValue mf_param_version[] = {
//     {.value = MysterFlipGameVerionGold, .str = "Gold", .hex_value = 0x01},
//     {.value = MysterFlipGameVerionSilver, .str = "Silver", .hex_value = 0x02},
//     {.value = MysterFlipGameVerionCrystal, .str = "Crystal", .hex_value = 0x01},
//     // TODO: Support for Pokémon Pikachu 2 GS
// };

typedef enum {
    MysteryFlipMainMenuScene,
    MysteryFlipReadScene,
    MysteryFlipConfigureScene,
    MysteryFlipConfigureTrainerNameScene,
    MysteryFlipSceneCount,
} MysteryFlipScene;

typedef enum {
    MysteryFlipMainMenuView, // Submenu module
    MysteryFlipStartView, // Popup module
    MysteryFlipConfigureView, // VariableItemListView
    MysteryFlipConfigureTextInputView, //TextInput for Configure
} MysteryFlipView;

typedef enum {
    MysteryFlipMainMenuSceneStartIndex,
    MysteryFlipMainMenuSceneConfigureIndex,
} MysteryFlipMainMenuSceneIndex;

typedef enum {
    MysteryFlipMainMenuSceneStartEvent,
    MysteryFlipMainMenuSceneConfigureEvent,
} MysteryFlipMainMenuEvent;

typedef enum {
    MysteryFlipInfraredCustomEventHelloReceived,
} MysteryFlipInfraredCustomEvent;

typedef enum {
    MysteryFlipCustomEventTrainerNameTextEditResult,
    MysteryFlipConfigureCustomEventTrainerName,
} MysteryFlipConfigureCustomEvent;

enum MysteryFlipConfigureSettingIndex {
    MysteryFlipConfigureSettingIndexRegion,
    MysteryFlipConfigureSettingIndexVersion,
    MysteryFlipConfigureSettingIndexTrainerName,
};

typedef struct App {
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    VariableItemList* config_item_list;
    TextInput* text_input;

    // IR
    InfraredWorker* worker;
    // InfraredSignal *received_signal;

    // State
    uint8_t version;
    uint8_t region;
    char trainer_name[8];
} App;

void mystery_flip_main_menu_callback(void* context, uint32_t index) {
    App* app = context;
    switch(index) {
    // Start option is selected.
    case MysteryFlipMainMenuSceneStartIndex:
        scene_manager_set_scene_state(
            app->scene_manager, MysteryFlipMainMenuView, MysteryFlipMainMenuSceneStartIndex);
        scene_manager_handle_custom_event(app->scene_manager, MysteryFlipMainMenuSceneStartEvent);
        break;
    // Configure option is selected.
    case MysteryFlipMainMenuSceneConfigureIndex:
        scene_manager_set_scene_state(
            app->scene_manager, MysteryFlipMainMenuView, MysteryFlipMainMenuSceneConfigureIndex);
        scene_manager_handle_custom_event(
            app->scene_manager, MysteryFlipMainMenuSceneConfigureEvent);
        break;
    }
}
void mystery_flip_main_menu_scene_on_enter(void* context) {
    App* app = context;
    submenu_add_item(
        app->submenu,
        "Start",
        MysteryFlipMainMenuSceneStartIndex,
        mystery_flip_main_menu_callback,
        app);
    submenu_add_item(
        app->submenu,
        "Configure",
        MysteryFlipMainMenuSceneConfigureIndex,
        mystery_flip_main_menu_callback,
        app);

    // Keep track of which item in the submenu we are currently on.
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, MysteryFlipMainMenuView));
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipMainMenuView);
}
bool mystery_flip_main_menu_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        const uint32_t submenu_index = event.event;
        // Start option is selected.
        if(submenu_index == MysteryFlipMainMenuSceneStartEvent) {
            scene_manager_next_scene(scene_manager, MysteryFlipReadScene);
            consumed = true;
            // Configure option is selected.
        } else if(submenu_index == MysteryFlipMainMenuSceneConfigureEvent) {
            scene_manager_next_scene(scene_manager, MysteryFlipConfigureScene);
            consumed = true;
        }
    }

    return consumed;
}
void mystery_flip_main_menu_scene_on_exit(void* context) {
    App* app = context;
    submenu_reset(app->submenu);
}

void infrared_signal_received_callback(void* context, InfraredWorkerSignal* received_signal) {
    App* app = context;

    const uint32_t* timings;
    size_t timings_cnt;
    char buf[100];

    infrared_worker_get_raw_signal(received_signal, &timings, &timings_cnt);

    snprintf(buf, sizeof(buf), "\nRAW, %zu samples:\r", timings_cnt);
    message(buf);
    for(size_t i = 0; i < timings_cnt; ++i) {
        snprintf(buf, sizeof(buf), "%lu ", timings[i]);
        message(buf);
    }

    /*
    Hello message should be somewhere in the range of:
    270
    520
    270
    */

    if(timings_cnt == 3) {
        if(((timings[0] >= 250) && (timings[0] <= 300)) &&
           ((timings[1] >= 500) && (timings[1] <= 540)) &&
           ((timings[2] >= 250) && (timings[2] <= 300))) {
        }

        view_dispatcher_send_custom_event(
            app->view_dispatcher, MysteryFlipInfraredCustomEventHelloReceived);
        /* code */
    } else {
        // must be dealing with data message
        message("message not parsed as hello");
    }
}

void mystery_flip_start_scene_on_enter(void* context) {
    App* app = context;
    InfraredWorker* worker = app->worker;

    popup_set_header(app->popup, "Waiting...", 95, 26, AlignCenter, AlignBottom);
    popup_set_text(app->popup, "Awaiting connection.", 95, 30, AlignCenter, AlignTop);
    popup_set_icon(app->popup, 0, 0, &I_Charizard_64x64);

    infrared_worker_rx_set_received_signal_callback(
        worker, infrared_signal_received_callback, context);
    infrared_worker_rx_enable_blink_on_receiving(worker, true);
    infrared_worker_rx_start(worker);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipStartView);
}

void hello_finished_cb(void* context) {
    UNUSED(context);
    message("sent hello");
}

void ack_finished_cb(void* context) {
    UNUSED(context);
    message("sent ack");
}

/*
HIGH for 126 µs
LOW for 537 µs
HIGH for 126 µs
*/
void send_hello(void* context) {
    App* app = context;
    InfraredWorker* worker = app->worker;

    infrared_worker_tx_set_get_signal_callback(
        worker, infrared_worker_tx_get_signal_steady_callback, app);
    infrared_worker_tx_set_signal_sent_callback(worker, hello_finished_cb, app);

    message("sending hello...");
    uint32_t timings[] = {275, 517, 275};
    infrared_send_raw(timings, COUNT_OF(timings), true);

    // then listen again
    message("starting receiver again.");
    infrared_worker_rx_set_received_signal_callback(
        worker, infrared_signal_received_callback, context);
    infrared_worker_rx_start(worker);
}

/* 
HIGH for 126 µs
LOW for 725 µs
for every bit B that should be sent:
    HIGH for 52 µs
    if B is 0: LOW for 120 µs
    elseif B is 1: LOW for 299 µs
HIGH for 109 µs
LOW for 620 µs
*/
void send_data(void* context) {
    UNUSED(context);
}

void send_ack(void* context) {
    App* app = context;
    InfraredWorker* worker = app->worker;

    infrared_worker_tx_set_get_signal_callback(
        worker, infrared_worker_tx_get_signal_steady_callback, app);
    infrared_worker_tx_set_signal_sent_callback(worker, hello_finished_cb, app);
    message("sending ack...");
    uint32_t timings[] = {275, 517, 275};
    infrared_send_raw(timings, COUNT_OF(timings), true);
}

void send_data_message(void* context) {
    UNUSED(context);
}

bool mystery_flip_start_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    InfraredWorker* worker = app->worker;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MysteryFlipInfraredCustomEventHelloReceived) {
            message("Received Mystery Gift Hello Message.");
            infrared_worker_rx_stop(worker);
            furi_thread_flags_wait(
                0, FuriFlagWaitAny, 10); // wait to make sure IR receiver is stopped
            send_hello(context);
            consumed = true;
        }
    }

    return consumed;
}
void mystery_flip_start_scene_on_exit(void* context) {
    App* app = context;
    infrared_worker_rx_enable_blink_on_receiving(app->worker, false);
    infrared_worker_rx_set_received_signal_callback(app->worker, NULL, NULL);
    infrared_worker_rx_stop(app->worker);
}

static void mystery_flip_configure_trainer_name_scene_text_input_callback(void* context) {
    App* app = context;
    view_dispatcher_send_custom_event(
        app->view_dispatcher, MysteryFlipCustomEventTrainerNameTextEditResult);
}

void mystery_flip_trainer_text_input_scene_on_enter(void* context) {
    App* app = context;
    TextInput* text_input = app->text_input;

    text_input_set_header_text(text_input, "Trainer Name:");
    text_input_set_result_callback(
        text_input,
        mystery_flip_configure_trainer_name_scene_text_input_callback,
        app,
        app->trainer_name,
        8, // Trainer name max size. TODO: Set as constant somewhere.
        false);

    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipConfigureTextInputView);
}

bool mystery_flip_trainer_text_input_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MysteryFlipCustomEventTrainerNameTextEditResult) {
            scene_manager_search_and_switch_to_another_scene(
                app->scene_manager, MysteryFlipConfigureScene);
        }
        consumed = true;
    }

    return consumed;
}

void mystery_flip_trainer_text_input_scene_on_exit(void* context) {
    App* app = context;
    TextInput* text_input = app->text_input;
    text_input_reset(text_input);
}

static void config_region_change_callback(VariableItem* item) {
    App* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, MysteryFlipGameRegionText[index]);
    app->region = index;
}

static void config_version_change_callback(VariableItem* item) {
    App* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, MysteryFlipGameVersionText[index]);
    app->version = index;
}

static void mystery_flip_config_enter_callback(void* context, uint32_t index) {
    furi_assert(context);
    App* app = context;
    // If we are hovering over the Trainer Name option on the Configure screen's VariableItemList,
    // send the MysteryFlipConfigureCustomEventTrainerName event.
    if(index == MysteryFlipConfigureSettingIndexTrainerName) {
        view_dispatcher_send_custom_event(
            app->view_dispatcher, MysteryFlipConfigureCustomEventTrainerName);
    }
}

void mystery_flip_configure_scene_on_enter(void* context) {
    App* app = context;
    VariableItemList* var_item_list = app->config_item_list;
    VariableItem* item;

    item = variable_item_list_add(
        var_item_list, "Region", MysteryFlipGameRegionCount, config_region_change_callback, app);
    variable_item_set_current_value_index(item, app->region);
    variable_item_set_current_value_text(item, MysteryFlipGameRegionText[app->region]);

    item = variable_item_list_add(
        var_item_list, "Version", MysteryFlipGameVersionCount, config_version_change_callback, app);
    variable_item_set_current_value_index(item, app->version);
    variable_item_set_current_value_text(item, MysteryFlipGameVersionText[app->version]);

    item = variable_item_list_add(var_item_list, "Trainer Name", 0, NULL, app);
    // Handler for OK press.
    variable_item_list_set_enter_callback(var_item_list, mystery_flip_config_enter_callback, app);

    // TODO: Add configurable pokemon party here.

    // Keep track of what item in the list we were on when navigating back and forth between views.
    variable_item_list_set_selected_item(
        var_item_list,
        scene_manager_get_scene_state(app->scene_manager, MysteryFlipConfigureView));

    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipConfigureView);
}

bool mystery_flip_configure_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MysteryFlipConfigureCustomEventTrainerName) {
            scene_manager_next_scene(app->scene_manager, MysteryFlipConfigureTextInputView);
        }
        consumed = true;
    }

    return consumed;
}
void mystery_flip_configure_scene_on_exit(void* context) {
    App* app = context;
    scene_manager_set_scene_state(
        app->scene_manager,
        MysteryFlipConfigureView,
        variable_item_list_get_selected_item_index(app->config_item_list));
    variable_item_list_reset(app->config_item_list);
}

void (*const basic_scenes_scene_on_enter_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_enter,
    mystery_flip_start_scene_on_enter,
    mystery_flip_configure_scene_on_enter,
    mystery_flip_trainer_text_input_scene_on_enter,
};
bool (*const basic_scenes_scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    mystery_flip_main_menu_scene_on_event,
    mystery_flip_start_scene_on_event,
    mystery_flip_configure_scene_on_event,
    mystery_flip_trainer_text_input_scene_on_event,
};
void (*const basic_scenes_scene_on_exit_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_exit,
    mystery_flip_start_scene_on_exit,
    mystery_flip_configure_scene_on_exit,
    mystery_flip_trainer_text_input_scene_on_exit,
};
static const SceneManagerHandlers basic_scenes_scene_manager_handlers = {
    .on_enter_handlers = basic_scenes_scene_on_enter_handlers,
    .on_event_handlers = basic_scenes_scene_on_event_handlers,
    .on_exit_handlers = basic_scenes_scene_on_exit_handlers,
    .scene_num = MysteryFlipSceneCount,
};

static bool mystery_flip_custom_callback(void* context, uint32_t custom_event) {
    furi_assert(context);
    App* app = context;

    return scene_manager_handle_custom_event(app->scene_manager, custom_event);
}

static bool mystery_flip_back_event_callback(void* context) {
    furi_assert(context);
    App* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static App* app_alloc() {
    App* app = malloc(sizeof(App));

    app->scene_manager = scene_manager_alloc(&basic_scenes_scene_manager_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_enable_queue(app->view_dispatcher);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, mystery_flip_custom_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, mystery_flip_back_event_callback);

    app->submenu = submenu_alloc(app->submenu);
    app->popup = popup_alloc(app->popup);
    app->config_item_list = variable_item_list_alloc(app->config_item_list);
    app->text_input = text_input_alloc(app->text_input);
    app->region = 0; // initialize region state
    app->version = 0; // initialize version state
    strncpy(app->trainer_name, "Brodan", 7); // initialize trainer name state

    app->worker = infrared_worker_alloc();

    // Add main menu Submenu view.
    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipMainMenuView, submenu_get_view(app->submenu));
    // Add start Popup view.
    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipStartView, popup_get_view(app->popup));
    // Add configure VariableItemList view.
    view_dispatcher_add_view(
        app->view_dispatcher,
        MysteryFlipConfigureView,
        variable_item_list_get_view(app->config_item_list));
    // Add configure's TextInput view.
    view_dispatcher_add_view(
        app->view_dispatcher,
        MysteryFlipConfigureTextInputView,
        text_input_get_view(app->text_input));
    return app;
}

static void app_free(App* app) {
    furi_assert(app);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipMainMenuView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipStartView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipConfigureView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipConfigureTextInputView);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    submenu_free(app->submenu);
    popup_free(app->popup);
    variable_item_list_free(app->config_item_list);
    infrared_worker_free(app->worker);
    text_input_free(app->text_input);
    free(app);
}

int32_t mystery_flip_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();

    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(app->scene_manager, MysteryFlipMainMenuScene);
    view_dispatcher_run(app->view_dispatcher);

    app_free(app);
    return 0;
}