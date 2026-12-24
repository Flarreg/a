#pragma once
// The panel behind the button in the main menu.
#include <string>

namespace lab {

struct Panel {
    static void open();
    static void showResult(bool stopped, std::string const& problem);
};

}
