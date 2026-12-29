#pragma once
// Il firmware ARM usa enumerazioni della misura minima (-fshort-enums). Qui si fa lo stesso per le
// classi che i pacchetti possono ereditare, cosi' le strutture combaciano byte per byte.
#if defined(SWIG) || !defined(__arm__)
#define OD_ENUM enum
#else
#define OD_ENUM enum __attribute__((packed))
#endif
