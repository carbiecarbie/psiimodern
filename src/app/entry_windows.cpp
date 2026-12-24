// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/play.h"
#include <vector>

int wmain(int argc,wchar_t** argv) {
    return psii::app::play(std::vector<std::filesystem::path>(argv,argv+argc));
}
