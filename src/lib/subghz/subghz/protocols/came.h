/* came: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/came.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_CAME_NAME "CAME"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_came;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_came (sgtab_protocols[SGTAB_CAME])
#endif
