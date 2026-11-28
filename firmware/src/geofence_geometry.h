/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_GEOFENCE_GEOMETRY_H
#define EDGEZ_GEOFENCE_GEOMETRY_H
#include <stdbool.h>
#include <stdint.h>
#define GEOFENCE_MAX_POINTS 16
/* Circle=0; axis-aligned rectangle (includes squares)=1; simple polygon=2. */
struct geofence_geometry { uint8_t shape, count; double lat[16], lon[16]; };
bool geofence_geometry_valid(const struct geofence_geometry *g);
bool geofence_geometry_contains(const struct geofence_geometry *g, double lat, double lon);
#endif
