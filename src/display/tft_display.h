#ifndef TFT_DISPLAY_H
#define TFT_DISPLAY_H

#include "../utils/data_manager.h"

bool initTFTDisplay();
void renderDashboardScreen(const SystemState& state);

#endif // TFT_DISPLAY_H