/* Treadmill37: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/treadmill37.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_TREADMILL37_NAME "Treadmill37"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_treadmill37;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_treadmill37 (sgtab_protocols[SGTAB_TREADMILL37])
#endif
