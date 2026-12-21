// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef HEADER_ONLY
#include <Moira.h>
int main() {return 0;}
#else
#include "console/processors.h"
struct EmptyBoard final : psii::MainBus {
    psii::Time time() const override {return 0;}
    void advance(psii::Time) override {}
    std::uint16_t access(psii::MainCycle) override {return 0;}
};
int main() {
    EmptyBoard board;
    psii::MainCpu reference(board);
    reference.initialize({});
    return reference.getPC()!=0;
}
#endif
