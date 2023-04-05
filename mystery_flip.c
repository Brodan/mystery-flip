#include <furi.h>
#include <furi_hal.h>

#include <gui/gui.h>
#include <input/input.h>

#include "mystery_flip_icons.h"

typedef struct {
    uint8_t x, y;
} ImagePosition;

// static ImagePosition image_position = {.x = 0, .y = 0};

// static int ho_oh_frame = 1;

// Screen is 128x64 px
static void app_draw_callback(Canvas* canvas, void* ctx) {
    UNUSED(ctx);

    canvas_clear(canvas);
    // canvas_draw_icon(canvas, image_position.x % 128, image_position.y % 64, &I_charizard);
    canvas_draw_icon(canvas, 5, 11, &I_hooh_1);

    canvas_draw_str(canvas, 83, 37, "Start");

    canvas_draw_icon(canvas, 116, 30, &I_ButtonRight_4x7);
    canvas_draw_icon(canvas, 74, 30, &I_ButtonLeft_4x7);
}

static void app_input_callback(InputEvent* input_event, void* ctx) {
    furi_assert(ctx);

    FuriMessageQueue* event_queue = ctx;
    furi_message_queue_put(event_queue, input_event, FuriWaitForever);
}

int32_t mystery_flip_app(void* p) {
    UNUSED(p);
    FuriMessageQueue* event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, app_draw_callback, view_port);
    view_port_input_callback_set(view_port, app_input_callback, event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent event;

    bool running = true;
    while(running) {
        if(furi_message_queue_get(event_queue, &event, 100) == FuriStatusOk) {
            if((event.type == InputTypePress) || (event.type == InputTypeRepeat)) {
                switch(event.key) {
                case InputKeyLeft:
                    // change text to right option
                    break;
                case InputKeyRight:
                    // change text to left option
                    //
                    break;
                case InputKeyUp:
                    //
                    break;
                case InputKeyDown:
                    //
                    break;
                case InputKeyOk:
                    // start or change to config or exit
                    break;
                case InputKeyBack:
                    running = false;
                    break;
                default:
                    break;
                }
            }
        }
        view_port_update(view_port);
    }

    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_message_queue_free(event_queue);

    furi_record_close(RECORD_GUI);

    return 0;
}

/*

GUI for Start/Config/Exit Menu

canvas_set_font(canvas, FontPrimary);

canvas_draw_str(canvas, 87, 37, "Exit");
OR
canvas_draw_str(canvas, 80, 37, "Config");
OR
canvas_draw_str(canvas, 83, 37, "Start");

canvas_draw_icon(canvas, 116, 30, &I_ButtonRight_4x7);
canvas_draw_icon(canvas, 74, 30, &I_ButtonLeft_4x7);

extern const Icon I_charizard;
canvas_draw_icon(canvas, 2, -1, &I_charizard);

*/