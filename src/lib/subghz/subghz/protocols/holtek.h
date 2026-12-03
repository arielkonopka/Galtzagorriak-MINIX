/* Holtek: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/holtek.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_HOLTEK_NAME "Holtek"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_holtek;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_holtek (sgtab_protocols[SGTAB_HOLTEK])
#endif
