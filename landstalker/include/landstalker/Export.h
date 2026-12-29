#ifndef _LANDSTALKER_EXPORT_H_
#define _LANDSTALKER_EXPORT_H_

// CMake defines landstalker_EXPORTS only while compiling the shared library.
#if defined(LANDSTALKER_SHARED) && defined(_WIN32)
#  if defined(landstalker_EXPORTS)
#    define LANDSTALKER_DATA __declspec(dllexport)
#  else
#    define LANDSTALKER_DATA __declspec(dllimport)
#  endif
#else
#  define LANDSTALKER_DATA
#endif

#endif // _LANDSTALKER_EXPORT_H_
