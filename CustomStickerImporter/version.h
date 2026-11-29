// Single source of truth for the version. Also included by version.rc, so
// keep this file to plain #defines.
#ifndef CSI_VERSION_H
#define CSI_VERSION_H

#define CSI_VERSION_MAJOR 1
#define CSI_VERSION_MINOR 0
#define CSI_VERSION_PATCH 1

// rc.exe can't stringize/concatenate reliably, so the strings are spelled out.
#define CSI_VERSION_STR      "1.0.1"
#define CSI_VERSION_FULL_STR "1.0.1.0"

#endif
