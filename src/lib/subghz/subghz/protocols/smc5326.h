/* SMC5326: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/smc5326.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_SMC5326_NAME "SMC5326"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_smc5326;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_smc5326 (sgtab_protocols[SGTAB_SMC5326])
#endif
