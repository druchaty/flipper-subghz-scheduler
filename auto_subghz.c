#include "auto_subghz.h"

// Draw callback
static void auto_subghz_draw_callback(Canvas* canvas, void* context) {
    AutoSubGhzApp* app = context;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);

    if(app->is_transmitting) {
        canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignTop, "Transmitting...");

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignTop, SIGNAL_FILE_PATH);
    } else {
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignTop, "Transmission completed!");
    }
}

// Load and parse signal file
static bool auto_subghz_load_file(AutoSubGhzApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);

    FURI_LOG_I(TAG, "Allocating app->fff_data_file...");
    app->fff_data_file = flipper_format_file_alloc(storage);

    bool success = false;
    do {
        FURI_LOG_I(TAG, "Opening the file...");
        if(!flipper_format_file_open_existing(app->fff_data_file, SIGNAL_FILE_PATH)) {
            FURI_LOG_E(TAG, "Cannot open file: %s", SIGNAL_FILE_PATH);
            break;
        }
        FURI_LOG_I(TAG, "File '%s' successfully opened", SIGNAL_FILE_PATH);

        FURI_LOG_I(TAG, "Reading frequency...");
        if(!flipper_format_read_uint32(app->fff_data_file, "Frequency", &app->frequency, 1)) {
            FURI_LOG_E(TAG, "Cannot read Frequency");
            break;
        }
        FURI_LOG_I(TAG, "Frequency: %lu Hz", app->frequency);

        FURI_LOG_I(TAG, "Reading preset...");
        if(!flipper_format_read_string(app->fff_data_file, "Preset", app->preset_name)) {
            FURI_LOG_E(TAG, "Cannot read Preset");
            break;
        }
        FURI_LOG_I(TAG, "Preset: %s", furi_string_get_cstr(app->preset_name));

        FURI_LOG_I(TAG, "Reading protocol...");
        if(!flipper_format_read_string(app->fff_data_file, "Protocol", app->protocol_name)) {
            FURI_LOG_E(TAG, "Cannot read Protocol");
            break;
        }
        FURI_LOG_I(TAG, "Protocol: %s", furi_string_get_cstr(app->protocol_name));

        success = true;

    } while(false);

    FURI_LOG_I(TAG, "Free app->fff_data_file");
    flipper_format_free(app->fff_data_file);
    furi_record_close(RECORD_STORAGE);

    return success;
}

// Main entry point
int32_t auto_subghz_app_main(void* p) {
    UNUSED(p);

    FURI_LOG_I(TAG, "=== App started ===");

    AutoSubGhzApp* app = malloc(sizeof(AutoSubGhzApp));
    memset(app, 0, sizeof(AutoSubGhzApp));

    // Open records
    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    // Create viewport
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, auto_subghz_draw_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    // Initialize strings
    app->preset_name = furi_string_alloc();
    app->protocol_name = furi_string_alloc();

    // Initialize SubGhz
    FURI_LOG_I(TAG, "Initializing SubGhz subsystem...");
    subghz_devices_init();

    app->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!app->device) {
        FURI_LOG_E(TAG, "Device not found!");
        goto cleanup;
    }
    FURI_LOG_I(TAG, "Device found: %s", SUBGHZ_DEVICE_CC1101_INT_NAME);

    // Create environment
    app->environment = subghz_environment_alloc();
    subghz_environment_set_protocol_registry(app->environment, (void*)&subghz_protocol_registry);

    // Read signal file
    FURI_LOG_I(TAG, "Loading file...");
    if(!auto_subghz_load_file(app)) {
        FURI_LOG_E(TAG, "Failed to load file");
        goto cleanup;
    }

    // Show transmitting screen
    app->is_transmitting = true;
    view_port_update(app->view_port);

    // Start transmission
    notification_message(app->notifications, &sequence_blink_start_magenta);

    subghz_devices_begin(app->device);
    subghz_devices_reset(app->device);

    subghz_devices_load_preset(app->device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(app->device, app->frequency);

    app->fff_data_raw = flipper_format_string_alloc();
    subghz_protocol_raw_gen_fff_data(
        app->fff_data_raw, SIGNAL_FILE_PATH, subghz_devices_get_name(app->device));

    app->transmitter =
        subghz_transmitter_alloc_init(app->environment, furi_string_get_cstr(app->protocol_name));

    SubGhzProtocolStatus status =
        subghz_transmitter_deserialize(app->transmitter, app->fff_data_raw);
    if(status != SubGhzProtocolStatusOk) {
        FURI_LOG_E(
            TAG,
            "subghz tx_from_file: \033[0;31mError deserialize protocol\033[0m %d\r\n",
            status);
        goto cleanup;
    }

    furi_hal_power_suppress_charge_enter();

    FURI_LOG_I(
        TAG,
        "Transmitting \033[0;33m%s\033[0m. Frequency=%lu, Protocol=%s\r\n",
        SIGNAL_FILE_PATH,
        app->frequency,
        furi_string_get_cstr(app->protocol_name));

    // Delay in downloading files and other preparatory processes
    furi_delay_ms(200);

    if(subghz_devices_start_async_tx(app->device, subghz_transmitter_yield, app->transmitter)) {
        while(!subghz_devices_is_async_complete_tx(app->device)) {
            FURI_LOG_I(TAG, "Transmission...");
            furi_delay_ms(500);
        }
        FURI_LOG_I(TAG, "Transmitted. Stopping transmition...");
        subghz_devices_stop_async_tx(app->device);
    }

    subghz_transmitter_stop(app->transmitter);

    furi_hal_power_suppress_charge_exit();

    if(app->device) {
        FURI_LOG_I(TAG, "SubGhz sleep and end");
        subghz_devices_sleep(app->device);
        subghz_devices_end(app->device);
    }

    // Show completion
    notification_message(app->notifications, &sequence_blink_stop);
    app->is_transmitting = false;
    view_port_update(app->view_port);
    furi_delay_ms(1000);

cleanup:
    FURI_LOG_I(TAG, "Cleanup...");

    FURI_LOG_I(TAG, "Free transmitter");
    subghz_transmitter_free(app->transmitter);

    FURI_LOG_I(TAG, "Free app->fff_data_raw");
    flipper_format_free(app->fff_data_raw);

    FURI_LOG_I(TAG, "subghz_devices_deinit()");
    subghz_devices_deinit();

    FURI_LOG_I(TAG, "Free environment");
    subghz_environment_free(app->environment);

    FURI_LOG_I(TAG, "Free strings");
    furi_string_free(app->preset_name);
    furi_string_free(app->protocol_name);

    FURI_LOG_I(TAG, "Free GUI");
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);

    FURI_LOG_I(TAG, "Close records");
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    FURI_LOG_I(TAG, "Free app");
    free(app);

    FURI_LOG_I(TAG, "=== App exiting ===");
    return 0;
}
