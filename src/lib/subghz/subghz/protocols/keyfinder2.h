/* KeyFinder2: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/keyfinder2.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_KEYFINDER2_NAME "KeyFinder2"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_keyfinder2;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_keyfinder2 (sgtab_protocols[SGTAB_KEY_FINDER2])
#endif
