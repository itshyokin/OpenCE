/*
CELT_0110.C

CELT 0.11.0 (libcelt), built as one file: README.md.
*/

#include "celt_0110.h"

#define CELT_BUILD 1
/* (the request that turns the signalling byte off, which FMOD's frames have
not got, is Opus's) */
#define OPUS_BUILD 1
#define CUSTOM_MODES 1
#define ENABLE_POSTFILTER 1
#define VAR_ARRAYS 1
#define HAVE_LRINT 1
#define HAVE_LRINTF 1
#define CELT_VERSION "0.11.0"

#include "libcelt/bands.c"
#include "libcelt/celt.c"
#include "libcelt/cwrs.c"
#include "libcelt/entcode.c"
#include "libcelt/entdec.c"
#include "libcelt/entenc.c"
#include "libcelt/kiss_fft.c"
#include "libcelt/laplace.c"
#include "libcelt/mathops.c"
#include "libcelt/mdct.c"
#include "libcelt/modes.c"
#include "libcelt/pitch.c"
#include "libcelt/plc.c"
#include "libcelt/quant_bands.c"
#include "libcelt/rate.c"
#include "libcelt/vq.c"
