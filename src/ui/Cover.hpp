#pragma once
// The dark screen with the progress bar that covers the flickering test levels. It also swallows clicks.
#include "core/Runner.hpp"

namespace lab {

struct Cover {
    static void show();
    static void refresh(Runner const& runner);
    static void hide();
};

}
