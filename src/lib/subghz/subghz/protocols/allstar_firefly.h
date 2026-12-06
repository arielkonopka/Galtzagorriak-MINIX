/* allstar_firefly: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/allstar_firefly.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_ALLSTAR_FIREFLY_NAME "Allstar Firefly"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_allstar_firefly;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_allstar_firefly (sgtab_protocols[SGTAB_ALLSTAR_FIREFLY])
#endif
