/* Marantec24: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/marantec24.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_MARANTEC24_NAME "Marantec24"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_marantec24;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_marantec24 (sgtab_protocols[SGTAB_MARANTEC24])
#endif
