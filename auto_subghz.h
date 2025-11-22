#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/canvas.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <lib/subghz/subghz_setting.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/transmitter.h>
#include <lib/subghz/protocols/protocol_items.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#define TAG              "AutoSubGhz"
#define SIGNAL_FILE_PATH "/ext/subghz/D_on.sub"

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notifications;

    // SubGhz components
    SubGhzEnvironment* environment;
    SubGhzTransmitter* transmitter;
    const SubGhzDevice* device;
    FlipperFormat* fff_data_file;
    FlipperFormat* fff_data_raw;

    // State
    bool is_transmitting;
    uint32_t frequency;
    FuriString* preset_name;
    FuriString* protocol_name;
} AutoSubGhzApp;
