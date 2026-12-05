/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#ifndef IMX23_DEMO_USB_MSC_LUNS_H
#define IMX23_DEMO_USB_MSC_LUNS_H

#include "hal.h"

/* Register the USB mass storage LUNs (LUN0: RAMdisk, LUN1: NAND via dhara)
   with the usb_msc module. Call before usb_rndis_start() (i.e. before
   usb_net_start()). Returns false if a required backing store failed to
   start. */
bool usb_msc_luns_start(BaseSequentialStream *chp);
/* Call only while holding nand_dhara_mutex(). */
bool usb_msc_luns_owned(void);
bool usb_msc_luns_stop(void);

#endif
