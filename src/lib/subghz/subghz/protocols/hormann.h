/* Hormann HSM: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/hormann.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_HORMANN_HSM_NAME "Hormann HSM"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_hormann;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_hormann (sgtab_protocols[SGTAB_HORMANN])
#endif
