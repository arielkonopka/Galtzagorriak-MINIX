/* Clemsa: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/clemsa.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_CLEMSA_NAME "Clemsa"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_clemsa;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_clemsa (sgtab_protocols[SGTAB_CLEMSA])
#endif
