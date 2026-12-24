// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/play.h"
#include "app/platform.h"
#include <cstdlib>
#include <vector>

namespace {
// An XDG folder counts only when it is absolute.
std::filesystem::path environment(const char* name) {
    const char* value=std::getenv(name);
    return value && *value=='/' ? std::filesystem::path(value) : std::filesystem::path{};
}
}

int main(int argc,char** argv) {
    auto data=environment("XDG_DATA_HOME");
    if(const auto home=environment("HOME");data.empty() && !home.empty()) data=home/".local"/"share";
    if(!data.empty()) psii::platform::place.folder=data/"PSIIModern"/"shared";
    return psii::app::play(std::vector<std::filesystem::path>(argv,argv+argc));
}
