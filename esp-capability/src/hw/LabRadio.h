#pragma once

namespace caphw {

/**
 * SoftAP or STA join for the channel sweep.
 * Wi-Fi configuration is stored in RAM so the saved Fritzbox credentials stay in NVS.
 * No RF, PLL, or PHY register is written.
 */
void labStartAp(int channel);
void labSetChannel(int channel);
void labJoinSweep();
void labPrintWifi();

/** SoftAP only. Sends ordinary UDP datagrams. Does not call a PHY test TX. */
void labBurst(int count);

/** Read the dump-control addresses and four SRAM words. Does not write them. */
void labPeek();

}  // namespace caphw
