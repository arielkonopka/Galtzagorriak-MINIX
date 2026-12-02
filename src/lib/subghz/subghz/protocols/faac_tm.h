/* Faac TM: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/faac_tm.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_FAAC_TM_NAME "Faac TM"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_faac_tm;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_faac_tm (sgtab_protocols[SGTAB_FAAC_TM])
#endif
