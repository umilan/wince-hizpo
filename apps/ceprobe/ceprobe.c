/*
 * CE Probe - all-in-one Windows CE 6.0 explorer for car head units
 * (developed for the HIZPO / Saiyeeka RAV4 head unit, MTK, 800x480).
 * System & hardware detection, I/O detection and tests, file browser with preview and copy,
 * UI image crawler/exporter, reverse-engineering helpers, event & error log.
 *
 * Built freestanding with clang (armv4t, ARM mode) + ld.lld + build.py (no CE SDK needed).
 */
#include "base.h"
#include "info.c"
#include "jobs.c"
#include "ui.c"
