#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include "mystery_flip_icons.h"
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/text_input.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include "mg_protocol.h"

#define TAG "MysteryFlip"

typedef struct {
    const char* name;
    uint8_t code;
} MysteryFlipRegion;

static const MysteryFlipRegion regions[] = {
    {"USA", 0x90},
    {"ESP", 0x96},
    {"ITA", 0x99},
    {"FRA", 0x9A},
    {"GER", 0x9F},
};

static const char* const gift_type_names[] = {"Item", "Decor"};

static const char* const item_names[MG_GIFT_COUNT] = {
    "Berry",       "PrzCureBerry", "Mint Berry",  "Ice Berry",    "Burnt Berry",  "PsnCureBerry",
    "Guard Spec.", "X Defend",     "X Attack",    "Bitter Berry", "Dire Hit",     "X Special",
    "X Accuracy",  "Eon Mail",     "Morph Mail",  "Music Mail",   "MiracleBerry", "Gold Berry",
    "Revive",      "Great Ball",   "Super Repel", "Max Repel",    "Elixer",       "Ether",
    "Water Stone", "Fire Stone",   "Leaf Stone",  "Thunderstone", "Max Ether",    "Max Elixer",
    "Max Revive",  "Scope Lens",   "HP Up",       "PP Up",        "Rare Candy",   "Bluesky Mail",
    "Mirage Mail",
};

static const char* const decoration_names[MG_GIFT_COUNT] = {
    "Jigglypuff Doll",
    "Poliwag Doll",
    "Diglett Doll",
    "Staryu Doll",
    "Magikarp Doll",
    "Oddish Doll",
    "Gengar Doll",
    "Shellder Doll",
    "Grimer Doll",
    "Voltorb Doll",
    "Clefairy Poster",
    "Jigglypuff Poster",
    "Super NES",
    "Weedle Doll",
    "Geodude Doll",
    "Machop Doll",
    "Magna Plant",
    "Tropic Plant",
    "NES",
    "Nintendo 64",
    "Bulbasaur Doll",
    "Squirtle Doll",
    "Pink Bed",
    "Polkadot Bed",
    "Red Carpet",
    "Blue Carpet",
    "Yellow Carpet",
    "Green Carpet",
    "Jumbo Plant",
    "Virtual Boy",
    "Big Onix Doll",
    "Pikachu Poster",
    "Big Lapras Doll",
    "Surf Pikachu Doll",
    "Pikachu Bed",
    "Unown Doll",
    "Tentacool Doll",
};

#define DEFAULT_SENDER "FLIPPER"

#define SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC   0x4D
#define SETTINGS_VERSION 1 // Increase when MysteryFlipSettings changes

typedef struct {
    uint8_t region;
    uint8_t decoration;
    uint8_t gift;
    char sender[MG_NAME_MAX + 1];
} MysteryFlipSettings;

typedef enum {
    MysteryFlipMainMenuScene,
    MysteryFlipStartScene,
    MysteryFlipConfigureScene,
    MysteryFlipGiftScene,
    MysteryFlipSenderScene,
    MysteryFlipSceneCount,
} MysteryFlipScene;

typedef enum {
    MysteryFlipMainMenuView, // Submenu module, also used by the gift list
    MysteryFlipStartView, // Popup module
    MysteryFlipConfigureView, // VariableItemList module
    MysteryFlipSenderView, // TextInput module
} MysteryFlipView;

enum {
    MainMenuStart,
    MainMenuConfigure,
};

// Sent by the link thread. Must not clash with the menu indexes.
enum {
    LinkAttemptEvent = 100, // After each attempt
    LinkTimeoutEvent,
};

#define LINK_TIMEOUT_MS (60 * 1000)

typedef struct App {
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    VariableItemList* config_item_list;
    TextInput* text_input;
    // Shown by config_item_list, which keeps pointers to them
    char gift_label[32];
    char sender_label[24];
    // TextInput edits in place, so work on a copy in case the user backs out
    char sender_edit[MG_NAME_MAX + 1];

    FuriThread* link_thread;
    volatile bool link_stop;
    uint32_t link_attempts;
    MgResult link_result; // Of the latest attempt
    char link_text[48];

    MysteryFlipSettings settings;
} App;

static void settings_load(App* app) {
    MysteryFlipSettings* settings = &app->settings;
    bool loaded = saved_struct_load(
        SETTINGS_PATH, settings, sizeof(*settings), SETTINGS_MAGIC, SETTINGS_VERSION);
    // These values index arrays, so check them even if the file looks intact.
    if(!loaded || settings->region >= COUNT_OF(regions) ||
       settings->decoration >= COUNT_OF(gift_type_names) || settings->gift >= MG_GIFT_COUNT ||
       settings->sender[0] == '\0' || settings->sender[MG_NAME_MAX] != '\0') {
        memset(settings, 0, sizeof(*settings));
        settings->gift = MG_RARE_CANDY;
        strlcpy(settings->sender, DEFAULT_SENDER, sizeof(settings->sender));
    }
}

static void settings_save(const App* app) {
    saved_struct_save(
        SETTINGS_PATH, &app->settings, sizeof(app->settings), SETTINGS_MAGIC, SETTINGS_VERSION);
}

static void submenu_callback(void* context, uint32_t index) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static void mystery_flip_main_menu_scene_on_enter(void* context) {
    App* app = context;
    submenu_add_item(app->submenu, "Start", MainMenuStart, submenu_callback, app);
    submenu_add_item(app->submenu, "Configure", MainMenuConfigure, submenu_callback, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, MysteryFlipMainMenuScene));
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipMainMenuView);
}

static bool mystery_flip_main_menu_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event > MainMenuConfigure) return false;
    // Return to the same item next time.
    scene_manager_set_scene_state(app->scene_manager, MysteryFlipMainMenuScene, event.event);
    scene_manager_next_scene(
        app->scene_manager,
        event.event == MainMenuStart ? MysteryFlipStartScene : MysteryFlipConfigureScene);
    return true;
}

static void mystery_flip_main_menu_scene_on_exit(void* context) {
    App* app = context;
    submenu_reset(app->submenu);
}

/*
 * The infrared API can't be used here: it always sends a carrier and groups received
 * pulses, but the Game Boy uses plain light and needs quick replies.
 */
static uint32_t link_now_us(void* context) {
    const uint32_t* start = context;
    return (DWT->CYCCNT - *start) / furi_hal_cortex_instructions_per_microsecond();
}

static void link_led(void* context, bool on) {
    UNUSED(context);
    furi_hal_gpio_write(&gpio_infrared_tx, on);
}

static bool link_light(void* context) {
    UNUSED(context);
    return !furi_hal_gpio_read(&gpio_infrared_rx); // The receiver's output is active low
}

static void link_tx_lock(void* context, bool lock) {
    UNUSED(context);
    if(lock) {
        furi_kernel_lock();
    } else {
        furi_kernel_unlock();
    }
}

/*
 * An exchange keeps the input service from running, so read the button directly. Ending
 * the exchange lets the service notice the press and send the usual event.
 */
static bool link_cancelled(void* context) {
    UNUSED(context);
    return !furi_hal_gpio_read(&gpio_button_back); // Active low
}

static int32_t link_thread_callback(void* context) {
    App* app = context;
    // Only matters if the receiver can't see where the game's payload ends.
    static const uint8_t ones_estimates[] = {50, 50, 72, 50, 50, 30};

    uint8_t payload[MG_PAYLOAD_LEN];
    mg_build_payload(payload, app->settings.sender, app->settings.decoration, app->settings.gift);

    uint32_t start;
    const MgHal hal = {
        .ctx = &start,
        .now_us = link_now_us,
        .led = link_led,
        .light = link_light,
        .tx_lock = link_tx_lock,
        .cancelled = link_cancelled,
    };

    furi_hal_power_insomnia_enter();
    furi_hal_gpio_write(&gpio_infrared_tx, false);
    furi_hal_gpio_init(&gpio_infrared_tx, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);
    furi_hal_gpio_init(&gpio_infrared_rx, GpioModeInput, GpioPullNo, GpioSpeedLow);

    const uint32_t link_started = furi_get_tick();
    while(!app->link_stop) {
        // Nothing else may delay a reply.
        furi_thread_set_current_priority(FuriThreadPriorityHighest);
        start = DWT->CYCCNT;
        app->link_result = mg_exchange(
            &hal,
            payload,
            regions[app->settings.region].code,
            ones_estimates[app->link_attempts % COUNT_OF(ones_estimates)]);
        furi_thread_set_current_priority(FuriThreadPriorityNormal);

        app->link_attempts++;
        FURI_LOG_I(
            TAG,
            "attempt %lu: seen %u/%u, payload end %s, %s",
            app->link_attempts,
            app->link_result.steps_seen,
            app->link_result.steps,
            app->link_result.payload_end_detected ? "detected" : "estimated",
            app->link_result.confirmed ? "confirmed" : "not confirmed");
        view_dispatcher_send_custom_event(app->view_dispatcher, LinkAttemptEvent);
        if(app->link_result.confirmed) break;
        if(furi_get_tick() - link_started >= furi_ms_to_ticks(LINK_TIMEOUT_MS)) {
            view_dispatcher_send_custom_event(app->view_dispatcher, LinkTimeoutEvent);
            break;
        }
        // Pause between attempts, so the rest of the system can catch up.
        for(int i = 0; i < 25 && !app->link_stop; i++)
            furi_delay_ms(10);
    }

    furi_hal_gpio_write(&gpio_infrared_tx, false);
    furi_hal_gpio_init(&gpio_infrared_tx, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(&gpio_infrared_rx, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_power_insomnia_exit();
    return 0;
}

static void mystery_flip_start_scene_on_enter(void* context) {
    App* app = context;

    popup_set_header(app->popup, "Linking...", 96, 14, AlignCenter, AlignBottom);
    popup_set_text(app->popup, "Don't press A\non Game Boy", 96, 22, AlignCenter, AlignTop);
    popup_set_icon(app->popup, 0, 0, &I_Charizard_64x64);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipStartView);

    app->link_stop = false;
    app->link_attempts = 0;
    furi_thread_start(app->link_thread);
}

static bool mystery_flip_start_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == LinkTimeoutEvent) {
        popup_set_header(app->popup, "Timed out", 96, 14, AlignCenter, AlignBottom);
        popup_set_text(app->popup, "Press Back\nto return", 96, 22, AlignCenter, AlignTop);
    } else if(app->link_result.confirmed) {
        popup_set_header(app->popup, "Gift sent!", 96, 14, AlignCenter, AlignBottom);
        popup_set_text(app->popup, "Check your\nGame Boy", 96, 22, AlignCenter, AlignTop);
    } else {
        snprintf(
            app->link_text,
            sizeof(app->link_text),
            "Attempt %lu\n\nWatch your\nGame Boy",
            app->link_attempts);
        popup_set_text(app->popup, app->link_text, 96, 20, AlignCenter, AlignTop);
    }
    return true;
}

static void mystery_flip_start_scene_on_exit(void* context) {
    App* app = context;
    app->link_stop = true;
    furi_thread_join(app->link_thread);
    popup_reset(app->popup);
}

enum {
    ConfigRowRegion,
    ConfigRowType,
    ConfigRowGift,
    ConfigRowSender,
};

static const char* gift_name(const App* app, uint8_t gift) {
    return app->settings.decoration ? decoration_names[gift] : item_names[gift];
}

static void config_update_gift_label(App* app) {
    snprintf(
        app->gift_label, sizeof(app->gift_label), "Gift: %s", gift_name(app, app->settings.gift));
}

static void config_region_change_callback(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->settings.region = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, regions[app->settings.region].name);
}

static void config_type_change_callback(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->settings.decoration = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, gift_type_names[app->settings.decoration]);
    config_update_gift_label(app);
}

static void config_enter_callback(void* context, uint32_t index) {
    App* app = context;
    if(index == ConfigRowGift || index == ConfigRowSender) {
        view_dispatcher_send_custom_event(app->view_dispatcher, index);
    }
}

static void mystery_flip_configure_scene_on_enter(void* context) {
    App* app = context;
    VariableItemList* list = app->config_item_list;
    VariableItem* item;

    item = variable_item_list_add(
        list, "Region", COUNT_OF(regions), config_region_change_callback, app);
    variable_item_set_current_value_index(item, app->settings.region);
    variable_item_set_current_value_text(item, regions[app->settings.region].name);

    item = variable_item_list_add(
        list, "Type", COUNT_OF(gift_type_names), config_type_change_callback, app);
    variable_item_set_current_value_index(item, app->settings.decoration);
    variable_item_set_current_value_text(item, gift_type_names[app->settings.decoration]);

    // These can be too long for the value column, so the label holds the whole row.
    config_update_gift_label(app);
    variable_item_list_add(list, app->gift_label, 0, NULL, app);
    snprintf(app->sender_label, sizeof(app->sender_label), "From: %s", app->settings.sender);
    variable_item_list_add(list, app->sender_label, 0, NULL, app);

    variable_item_list_set_enter_callback(list, config_enter_callback, app);
    variable_item_list_set_selected_item(
        list, scene_manager_get_scene_state(app->scene_manager, MysteryFlipConfigureScene));
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipConfigureView);
}

static bool mystery_flip_configure_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == ConfigRowGift) {
        scene_manager_next_scene(app->scene_manager, MysteryFlipGiftScene);
        return true;
    }
    if(event.event == ConfigRowSender) {
        scene_manager_next_scene(app->scene_manager, MysteryFlipSenderScene);
        return true;
    }
    return false;
}

static void mystery_flip_configure_scene_on_exit(void* context) {
    App* app = context;
    // Return to the same row next time.
    scene_manager_set_scene_state(
        app->scene_manager,
        MysteryFlipConfigureScene,
        variable_item_list_get_selected_item_index(app->config_item_list));
    variable_item_list_reset(app->config_item_list);
}

static void mystery_flip_gift_scene_on_enter(void* context) {
    App* app = context;
    for(uint8_t i = 0; i < MG_GIFT_COUNT; i++) {
        submenu_add_item(app->submenu, gift_name(app, i), i, submenu_callback, app);
    }
    submenu_set_selected_item(app->submenu, app->settings.gift);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipMainMenuView);
}

static bool mystery_flip_gift_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event >= MG_GIFT_COUNT) return false;
    app->settings.gift = event.event;
    scene_manager_previous_scene(app->scene_manager);
    return true;
}

static void mystery_flip_gift_scene_on_exit(void* context) {
    App* app = context;
    submenu_reset(app->submenu);
}

static void sender_entered_callback(void* context) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, 0);
}

static void mystery_flip_sender_scene_on_enter(void* context) {
    App* app = context;
    strlcpy(app->sender_edit, app->settings.sender, sizeof(app->sender_edit));
    text_input_set_header_text(app->text_input, "Sender name (_ = space)");
    text_input_set_result_callback(
        app->text_input,
        sender_entered_callback,
        app,
        app->sender_edit,
        sizeof(app->sender_edit),
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipSenderView);
}

static bool mystery_flip_sender_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    strlcpy(app->settings.sender, app->sender_edit, sizeof(app->settings.sender));
    scene_manager_previous_scene(app->scene_manager);
    return true;
}

static void mystery_flip_sender_scene_on_exit(void* context) {
    App* app = context;
    text_input_reset(app->text_input);
}

static void (*const scene_on_enter_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_enter,
    mystery_flip_start_scene_on_enter,
    mystery_flip_configure_scene_on_enter,
    mystery_flip_gift_scene_on_enter,
    mystery_flip_sender_scene_on_enter,
};
static bool (*const scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    mystery_flip_main_menu_scene_on_event,
    mystery_flip_start_scene_on_event,
    mystery_flip_configure_scene_on_event,
    mystery_flip_gift_scene_on_event,
    mystery_flip_sender_scene_on_event,
};
static void (*const scene_on_exit_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_exit,
    mystery_flip_start_scene_on_exit,
    mystery_flip_configure_scene_on_exit,
    mystery_flip_gift_scene_on_exit,
    mystery_flip_sender_scene_on_exit,
};
static const SceneManagerHandlers scene_manager_handlers = {
    .on_enter_handlers = scene_on_enter_handlers,
    .on_event_handlers = scene_on_event_handlers,
    .on_exit_handlers = scene_on_exit_handlers,
    .scene_num = MysteryFlipSceneCount,
};

static bool mystery_flip_custom_callback(void* context, uint32_t custom_event) {
    App* app = context;

    return scene_manager_handle_custom_event(app->scene_manager, custom_event);
}

static bool mystery_flip_back_event_callback(void* context) {
    App* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));

    app->scene_manager = scene_manager_alloc(&scene_manager_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, mystery_flip_custom_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, mystery_flip_back_event_callback);

    app->submenu = submenu_alloc();
    app->popup = popup_alloc();
    settings_load(app);
    app->config_item_list = variable_item_list_alloc();
    app->text_input = text_input_alloc();

    app->link_thread = furi_thread_alloc_ex("MysteryFlipLink", 2048, link_thread_callback, app);

    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipMainMenuView, submenu_get_view(app->submenu));
    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipStartView, popup_get_view(app->popup));
    view_dispatcher_add_view(
        app->view_dispatcher,
        MysteryFlipConfigureView,
        variable_item_list_get_view(app->config_item_list));
    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipSenderView, text_input_get_view(app->text_input));
    return app;
}

static void app_free(App* app) {
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipMainMenuView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipStartView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipConfigureView);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipSenderView);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    submenu_free(app->submenu);
    popup_free(app->popup);
    variable_item_list_free(app->config_item_list);
    text_input_free(app->text_input);
    furi_thread_free(app->link_thread);
    free(app);
}

int32_t mystery_flip_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();

    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(app->scene_manager, MysteryFlipMainMenuScene);
    view_dispatcher_run(app->view_dispatcher);

    settings_save(app);
    app_free(app);
    furi_record_close(RECORD_GUI);
    return 0;
}
