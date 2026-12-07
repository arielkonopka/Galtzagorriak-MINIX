/* freezer: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/freezer.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_FREEZER_NAME "Freezer"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_freezer;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_freezer (sgtab_protocols[SGTAB_FREEZER])
#endif
