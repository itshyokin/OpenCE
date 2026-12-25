# CELT 0.11.0

The decoder of the FMOD sound banks MCC's Halo 1 keeps its dialogue and music
in (port/linux/src/mcc_fmod.c). Opus, which CELT became part of, reads another
format.

- Upstream: <https://gitlab.xiph.org/xiph/celt>, as mirrored at
  <https://github.com/mumble-voip/celt-0.11.0>, commit
  `e18de7747fb1655e66bf8d291560587036bfe53c`.
- `libcelt/`: its files the decoder needs, unchanged. SHA-256 of
  `libcelt/celt.c`: `9e6f7e50d4b80c1dc72a4cf30cd12443bb8984908f77ea077e763f3e3297493f`.
- `celt_0110.c` builds them as one file, with the names in `celt_0110.h`.
- Licence: the two-clause BSD licence (`COPYING`).
