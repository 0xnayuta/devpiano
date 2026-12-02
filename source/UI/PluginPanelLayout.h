#pragma once

#include "UI/ViewHost.h"

namespace devpiano::ui {

// Single production source for the instrument-filter visibility layout swap.
// MainComponent and UI tests both consume this function.
inline void applyInstrumentFilterVisibility(ViewHost& viewHost, bool visible) {
    viewHost.setProperty("plugin-filter-combo", "visibility", visible);
    viewHost.setProperty("plugin-filter-combo", "width", visible ? 100 : 0);
    viewHost.setProperty("plugin-filter-combo", "margin", visible ? "0 6 0 0" : "0");
    viewHost.setProperty("plugin-selector", "width", visible ? 180 : 286);
    viewHost.relayoutContainer("plugin-action-row");
}

} // namespace devpiano::ui
