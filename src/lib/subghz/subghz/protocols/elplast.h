/* Elplast: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/elplast.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_ELPLAST_NAME "Elplast"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_elplast;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_elplast (sgtab_protocols[SGTAB_ELPLAST])
#endif
