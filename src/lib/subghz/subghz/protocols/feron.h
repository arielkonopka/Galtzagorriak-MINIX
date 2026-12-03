/* Feron: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/feron.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_FERON_NAME "Feron"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_feron;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_feron (sgtab_protocols[SGTAB_FERON])
#endif
