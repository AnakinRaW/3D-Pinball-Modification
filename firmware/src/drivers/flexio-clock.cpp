#include "flexio-clock.h"
#include "logging/logger.h"
#include <Arduino.h>

namespace {

/// RM CCM, CSCMR2 and CS1CDR: FLEXIO2_CLK_ROOT, which clocks FlexIO3 too, from PLL3 at 480 MHz
/// divided by 2 and by 2, which gives 120 MHz
constexpr uint32_t CLK_SEL_PLL3 = 3;
constexpr uint32_t CLK_PRED_2 = 1;
constexpr uint32_t CLK_PODF_2 = 1;
constexpr uint32_t CLK_SEL_MASK = CCM_CSCMR2_FLEXIO2_CLK_SEL(3);
constexpr uint32_t CLK_DIV_MASK = CCM_CS1CDR_FLEXIO2_CLK_PRED(7) | CCM_CS1CDR_FLEXIO2_CLK_PODF(7);
constexpr uint32_t CLK_SEL = CCM_CSCMR2_FLEXIO2_CLK_SEL(CLK_SEL_PLL3);
constexpr uint32_t CLK_DIV =
    CCM_CS1CDR_FLEXIO2_CLK_PRED(CLK_PRED_2) | CCM_CS1CDR_FLEXIO2_CLK_PODF(CLK_PODF_2);

/// Gets whether PLL3 runs at 480 MHz and reaches PLL3_SW_CLK, the source the root takes.
///
/// RM CCM_ANALOG, PLL_USB1: PLL3 runs at 20 times the 24 MHz crystal while it is powered,
/// enabled, locked and not bypassed, with DIV_SELECT 0. RM CCM, CCSR: PLL3_SW_CLK follows PLL3
/// while PLL3_SW_CLK_SEL is 0.
FLASHMEM bool pll3At480() {
    constexpr uint32_t RUNNING =
        CCM_ANALOG_PLL_USB1_POWER | CCM_ANALOG_PLL_USB1_ENABLE | CCM_ANALOG_PLL_USB1_LOCK;
    const uint32_t pll = CCM_ANALOG_PLL_USB1;
    return (pll & RUNNING) == RUNNING && (pll & CCM_ANALOG_PLL_USB1_BYPASS) == 0 &&
           (pll & CCM_ANALOG_PLL_USB1_DIV_SELECT) == 0 &&
           (CCM_CCSR & CCM_CCSR_PLL3_SW_CLK_SEL) == 0;
}

FLASHMEM bool rootAt120() {
    return (CCM_CSCMR2 & CLK_SEL_MASK) == CLK_SEL && (CCM_CS1CDR & CLK_DIV_MASK) == CLK_DIV;
}

/// Gets whether a module is in use.
///
/// PJRC's start-up turns every clock gate on, so the module's FLEXEN bit says whether it is in
/// use, and its gate only whether that bit can be read.
FLASHMEM bool inUse(Flexio flexio) {
    if (flexio == Flexio::TWO) {
        return (CCM_CCGR3 & CCM_CCGR3_FLEXIO2(CCM_CCGR_ON)) != 0 &&
               (FLEXIO2_CTRL & FLEXIO_CTRL_FLEXEN) != 0;
    }
    return (CCM_CCGR7 & CCM_CCGR7_FLEXIO3(CCM_CCGR_ON)) != 0 &&
           (FLEXIO3_CTRL & FLEXIO_CTRL_FLEXEN) != 0;
}

/// Opens or closes a module's clock gate.
FLASHMEM void gate(Flexio flexio, bool open) {
    if (flexio == Flexio::TWO) {
        constexpr uint32_t ON = CCM_CCGR3_FLEXIO2(CCM_CCGR_ON);
        CCM_CCGR3 = open ? CCM_CCGR3 | ON : CCM_CCGR3 & ~ON;
        return;
    }
    constexpr uint32_t ON = CCM_CCGR7_FLEXIO3(CCM_CCGR_ON);
    CCM_CCGR7 = open ? CCM_CCGR7 | ON : CCM_CCGR7 & ~ON;
}

}   // namespace

FLASHMEM bool flexioClockAt120(Flexio flexio, const char* who) {
    if (!pll3At480()) {
        logWarning(who, "PLL3 does not run at 480 MHz");
        return false;
    }
    if (rootAt120()) {
        return true;
    }
    const Flexio other = flexio == Flexio::TWO ? Flexio::THREE : Flexio::TWO;
    if (inUse(other)) {
        logWarning(who, "FlexIO%u runs on the shared clock root at another rate",
                   other == Flexio::TWO ? 2u : 3u);
        return false;
    }
    // RM CCM: the gate stays off while the root changes, and comes back on for a module that runs
    // already
    gate(flexio, false);
    CCM_CSCMR2 = (CCM_CSCMR2 & ~CLK_SEL_MASK) | CLK_SEL;
    CCM_CS1CDR = (CCM_CS1CDR & ~CLK_DIV_MASK) | CLK_DIV;
    (void)CCM_CS1CDR;
    gate(flexio, true);
    return rootAt120();
}
