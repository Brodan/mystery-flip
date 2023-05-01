#include <furi.h>
#include <gui/gui.h>
#include "mystery_flip_icons.h"
#include "mystery_flip.h"
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/variable_item_list.h>

#define TAG "myster_flip_app"
void message(char* message) {
    FURI_LOG_D(TAG, message);
    furi_delay_ms(10);
}
// typedef struct {
//     uint32_t value;
//     const char* str;
//     uint8_t hex_value;
// } MysterFlipConfigParamValue;

typedef enum {
    MysterFlipGameVerionGold,
    MysterFlipGameVerionSilver,
    MysterFlipGameVerionCrystal,
    // TODO: Support for Pokémon Pikachu 2 GS
    MysterFlipGameVersionCount,
} MysterFlipGameVerion;

typedef enum {
    MysterFlipGameRegionUSA,
    MysterFlipGameRegionESP,
    MysterFlipGameRegionITA,
    MysterFlipGameRegionFRA,
    MysterFlipGameRegionGER,
    MysterFlipGameRegionCount,
} MysterFlipGameRegion;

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

// static MysterFlipConfigParamValue mf_param_region[] = {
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
    MysteryFlipSceneCount,
} MysteryFlipScene;

typedef enum {
    MysteryFlipMainMenuView, // Submenu module
    MysterFlipStartView, // Popup module
    MysterFlipConfigureView, // VariableItemListView
} MysterFlipView;

typedef enum {
    MysteryFlipMainMenuSceneStartIndex,
    MysterFlipMainMenuSceneConfigureIndex,
} MysterFlipMainMenuSceneIndex;

typedef enum {
    MysteryFlipMainMenuSceneStartEvent,
    MysteryFlipMainMenuSceneConfigureEvent,
} MysteryFlipMainMenuEvent;

typedef struct App {
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    VariableItemList* config_item_list;

    // State
    uint8_t version;
    uint8_t region;
} App;

void mystery_flip_main_menu_callback(void* context, uint32_t index) {
    App* app = context;
    switch(index) {
    case MysteryFlipMainMenuSceneStartIndex:
        scene_manager_handle_custom_event(app->scene_manager, MysteryFlipMainMenuSceneStartEvent);
        break;
    case MysterFlipMainMenuSceneConfigureIndex:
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
        MysterFlipMainMenuSceneConfigureIndex,
        mystery_flip_main_menu_callback,
        app);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipMainMenuView);
}
bool mystery_flip_main_menu_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        const uint32_t submenu_index = event.event;

        if(submenu_index == MysteryFlipMainMenuSceneStartEvent) {
            scene_manager_next_scene(scene_manager, MysteryFlipReadScene);
            consumed = true;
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

void mystery_flip_start_scene_on_enter(void* context) {
    App* app = context;
    popup_set_header(app->popup, "Waiting...", 95, 26, AlignCenter, AlignBottom);
    popup_set_text(app->popup, "Pending incoming connection.", 95, 30, AlignCenter, AlignTop);
    popup_set_icon(app->popup, 0, 0, &I_Charizard_64x64);
    // TODO: Implement Mystery Gift Logic Here
    view_dispatcher_switch_to_view(app->view_dispatcher, MysterFlipStartView);
}
bool mystery_flip_start_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
void mystery_flip_start_scene_on_exit(void* context) {
    UNUSED(context);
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

void mystery_flip_configure_scene_on_enter(void* context) {
    App* app = context;
    VariableItemList* var_item_list = app->config_item_list;
    VariableItem* item;

    // variable _item_list_set_enter_callback - dont need to use because dont allow them to press enter
    // variable_item_list_set_selected_item - dont need to use because who care which item it starts on

    item = variable_item_list_add(
        var_item_list, "Region", MysterFlipGameRegionCount, config_region_change_callback, app);
    variable_item_set_current_value_index(item, app->region); // TODO: set value index properly
    variable_item_set_current_value_text(item, MysteryFlipGameRegionText[app->region]);

    item = variable_item_list_add(
        var_item_list, "Versions", MysterFlipGameVersionCount, config_version_change_callback, app);
    variable_item_set_current_value_index(item, app->version); // TODO: set value index properly
    variable_item_set_current_value_text(item, MysteryFlipGameVersionText[app->version]);

    view_dispatcher_switch_to_view(app->view_dispatcher, MysterFlipConfigureView);
}
bool mystery_flip_configure_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
void mystery_flip_configure_scene_on_exit(void* context) {
    App* app = context;
    variable_item_list_set_selected_item(app->config_item_list, 0);
    variable_item_list_reset(app->config_item_list);
}

void (*const basic_scenes_scene_on_enter_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_enter,
    mystery_flip_start_scene_on_enter,
    mystery_flip_configure_scene_on_enter,
};
bool (*const basic_scenes_scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    mystery_flip_main_menu_scene_on_event,
    mystery_flip_start_scene_on_event,
    mystery_flip_configure_scene_on_event,
};
void (*const basic_scenes_scene_on_exit_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_exit,
    mystery_flip_start_scene_on_exit,
    mystery_flip_configure_scene_on_exit,
};
static const SceneManagerHandlers basic_scenes_scene_manager_handlers = {
    .on_enter_handlers = basic_scenes_scene_on_enter_handlers,
    .on_event_handlers = basic_scenes_scene_on_event_handlers,
    .on_exit_handlers = basic_scenes_scene_on_exit_handlers,
    .scene_num = MysteryFlipSceneCount,
};

static bool myster_flip_custom_callback(void* context, uint32_t custom_event) {
    furi_assert(context);
    App* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, custom_event);
}

static bool myster_flip_back_event_callback(void* context) {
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
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, myster_flip_custom_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, myster_flip_back_event_callback);

    app->submenu = submenu_alloc(app->submenu);
    app->popup = popup_alloc(app->popup);
    app->config_item_list = variable_item_list_alloc(app->config_item_list);
    app->region = 1;
    app->version = 1;

    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipMainMenuView, submenu_get_view(app->submenu));
    view_dispatcher_add_view(
        app->view_dispatcher, MysterFlipStartView, popup_get_view(app->popup));
    view_dispatcher_add_view(
        app->view_dispatcher,
        MysterFlipConfigureView,
        variable_item_list_get_view(app->config_item_list));
    return app;
}

static void app_free(App* app) {
    furi_assert(app);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipMainMenuView);
    view_dispatcher_remove_view(app->view_dispatcher, MysterFlipStartView);
    view_dispatcher_remove_view(app->view_dispatcher, MysterFlipConfigureView);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    submenu_free(app->submenu);
    popup_free(app->popup);
    variable_item_list_free(app->config_item_list);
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