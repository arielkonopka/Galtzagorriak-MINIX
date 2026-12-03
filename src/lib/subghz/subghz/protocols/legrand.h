/* Legrand: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/legrand.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_LEGRAND_NAME "Legrand"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_legrand;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_legrand (sgtab_protocols[SGTAB_LEGRAND])
#endif
