/* Grimoire: miniaudio + stb_vorbis implementation unit (Ogg Vorbis decoding for music).
   stb_vorbis.c is installed next to the stb headers (vcpkg port stb). */
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
