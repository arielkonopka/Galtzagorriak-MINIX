/* Holtek_HT12X: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/holtek_ht12x.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_HOLTEK_HT12X_NAME "Holtek_HT12X"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_holtek_th12x;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_holtek_th12x (sgtab_protocols[SGTAB_HOLTEK_TH12X])
#endif
