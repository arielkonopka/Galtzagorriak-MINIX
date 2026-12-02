/* Ansonic: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/ansonic.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_ANSONIC_NAME "Ansonic"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_ansonic;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_ansonic (sgtab_protocols[SGTAB_ANSONIC])
#endif
