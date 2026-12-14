/* Units and wire ranges. All internal numbers are fixed-point integers. Pure. */
#ifndef SENTINEL_UNITS_H
#define SENTINEL_UNITS_H

#include <stdint.h>

typedef int32_t  speed_mm_s_t;
typedef int32_t  angular_mrad_s_t;
typedef int32_t  distance_mm_t;
typedef uint32_t lease_ms_t;
typedef uint16_t confidence_milli_t;
typedef uint64_t mono_ns_t;

/* Ingress (wire) ranges reject garbage. Core policy limits are stricter and come from config. */
#define WIRE_SPEED_MIN_MM_S      (-5000)
#define WIRE_SPEED_MAX_MM_S      5000
#define WIRE_ANGULAR_MIN_MRAD_S  (-10000)
#define WIRE_ANGULAR_MAX_MRAD_S  10000
#define WIRE_DISTANCE_MIN_MM     0
#define WIRE_DISTANCE_MAX_MM     20000 /* 20000 = nothing in range */
#define WIRE_LEASE_MIN_MS        1u
#define WIRE_LEASE_MAX_MS        5000u
#define WIRE_CONFIDENCE_MAX      1000u

#define NS_PER_MS                1000000ull

#endif
