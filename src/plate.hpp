#pragma once
#include <sc/plate.hpp>

namespace {
namespace linkPlates {

using Plate = sc::PlateModule;

struct Panel : sc::ui::PlateWidget {
    explicit Panel(Plate* m)
        : sc::ui::PlateWidget(m, makeConfig()) {}

    static sc::ui::PlateConfig makeConfig() {
        sc::ui::PlateConfig cfg;
        cfg.plugin = instance;
#ifdef SC_COMBINED
        cfg.lightSvg = "res/LinkPlate.svg";
        cfg.darkSvg = "res/LinkPlate-dark.svg";
#endif
        cfg.product = sc::ProductId::Link;
        cfg.hp = 2;
        cfg.showVerticalTitle = false;
        cfg.defaultDarkAccentHex = 0x6491ff;
        cfg.defaultLightAccentHex = 0x264dbc;
        return cfg;
    }
};

} // namespace linkPlates
} // namespace
