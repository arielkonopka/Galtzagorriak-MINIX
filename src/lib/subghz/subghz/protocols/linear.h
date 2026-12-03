/* Linear: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/linear.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_LINEAR_NAME "Linear"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_linear;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_linear (sgtab_protocols[SGTAB_LINEAR])
#endif
