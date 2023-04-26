#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>

typedef enum {
    MysteryFlipMainMenuScene,
    MysteryFlipSceneCount,
} MysteryFlipScene;

typedef enum {
    MysteryFlipSubmenuView,
} MysterFlipView;

typedef enum {
    MainMenuIndexStart,
    MainMenuIndexConfigure,
} MainMenuIndex;

typedef struct App {
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
} App;

void mystery_flip_main_menu_scene_on_enter(void* context) {
    App* app = context;
    submenu_add_item(app->submenu, "Start", MainMenuIndexStart, NULL, app);
    submenu_add_item(app->submenu, "Configure", MainMenuIndexConfigure, NULL, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, MysteryFlipSubmenuView);
}
bool mystery_flip_main_menu_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
void mystery_flip_main_menu_scene_on_exit(void* context) {
    UNUSED(context);
}

void (*const basic_scenes_scene_on_enter_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_enter,
};

bool (*const basic_scenes_scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    mystery_flip_main_menu_scene_on_event,
};

void (*const basic_scenes_scene_on_exit_handlers[])(void*) = {
    mystery_flip_main_menu_scene_on_exit,
};

static const SceneManagerHandlers basic_scenes_scene_manager_handlers = {
    .on_enter_handlers = basic_scenes_scene_on_enter_handlers,
    .on_event_handlers = basic_scenes_scene_on_event_handlers,
    .on_exit_handlers = basic_scenes_scene_on_exit_handlers,
    .scene_num = MysteryFlipSceneCount,
};

static bool basic_scene_custom_callback(void* context, uint32_t custom_event) {
    furi_assert(context);
    App* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, custom_event);
}

static bool basic_scene_back_event_callback(void* context) {
    furi_assert(context);
    App* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void basic_scene_tick_event_callback(void* context) {
    furi_assert(context);
    App* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

static App* app_alloc() {
    App* app = malloc(sizeof(App));
    app->scene_manager = scene_manager_alloc(&basic_scenes_scene_manager_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_enable_queue(app->view_dispatcher);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, basic_scene_tick_event_callback, 500);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, basic_scene_custom_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, basic_scene_back_event_callback);

    app->submenu = submenu_alloc(app->submenu);

    view_dispatcher_add_view(
        app->view_dispatcher, MysteryFlipSubmenuView, submenu_get_view(app->submenu));
    return app;
}

static void app_free(App* app) {
    furi_assert(app);
    view_dispatcher_remove_view(app->view_dispatcher, MysteryFlipSubmenuView);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    submenu_free(app->submenu);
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