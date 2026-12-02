/* KeyFinder: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/keyfinder.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_KEYFINDER_NAME "KeyFinder"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_keyfinder;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_keyfinder (sgtab_protocols[SGTAB_KEY_FINDER])
#endif
