/* Grimoire: miniaudio + stb_vorbis implementation unit (Ogg Vorbis decoding for music). */
#define STB_VORBIS_HEADER_ONLY
#include "../stb/stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "../stb/stb_vorbis.c"
