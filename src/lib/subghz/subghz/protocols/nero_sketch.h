/* Nero Sketch: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/nero_sketch.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_NERO_SKETCH_NAME "Nero Sketch"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_nero_sketch;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_nero_sketch (sgtab_protocols[SGTAB_NERO_SKETCH])
#endif
