/* doorbell32: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/doorbell32.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_DOORBELL32_NAME "Doorbell32"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_doorbell32;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_doorbell32 (sgtab_protocols[SGTAB_DOORBELL32])
#endif
