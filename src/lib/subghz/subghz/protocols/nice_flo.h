/* Nice FLO: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/nice_flo.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_NICE_FLO_NAME "Nice FLO"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_nice_flo;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_nice_flo (sgtab_protocols[SGTAB_NICE_FLO])
#endif
