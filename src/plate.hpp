#pragma once
#include <sc/plate.hpp>

namespace {
namespace plates {

using Plate = sc::PlateModule;

struct Panel : sc::ui::PlateWidget {
    explicit Panel(Plate* m)
        : sc::ui::PlateWidget(m, makeConfig()) {}

    static sc::ui::PlateConfig makeConfig() {
        sc::ui::PlateConfig cfg;
        cfg.plugin = instance;
        cfg.product = sc::ProductId::Link;
        cfg.hp = 2;
        cfg.showVerticalTitle = false;
        cfg.defaultDarkAccentHex = 0x6491ff;
        cfg.defaultLightAccentHex = 0x264dbc;
        return cfg;
    }
};

} // namespace plates
} // namespace
