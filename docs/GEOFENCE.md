# Geofence and device events

Both EZ-DEV54 and EZ-DEV01 register independent Geofence **31030** and Device
Event **31031** objects. Geofence is multi-instance: each endpoint can have up
to eight unrelated definitions with instance IDs 0..65534. It starts empty.
Nothing is added to Location 6 or GPS Acquisition 31028.

## IDs and standard models

The [OMA registry DDF](https://raw.githubusercontent.com/OpenMobileAlliance/lwm2m-registry/prod/DDF.xml)
was checked on 2026-11-28: no Geofence name or 31030/31031 entry was found.
[OMA Event Log 20](https://raw.githubusercontent.com/OpenMobileAlliance/lwm2m-registry/prod/20.xml)
uses log collection controls and opaque LogData; it does not define the typed
per-event schema used here. This implementation therefore follows this
repository's existing 31026/31028/31029 vendor-model convention, with consecutive
project-local 31030/31031. These IDs are not asserted to be OMNA allocated,
universally collision-free or available for public registration. Confirm the
vendor allocation before interoperable product deployment. No standard Object
ID or Resource is redefined. XML descriptors are in `docs/lwm2m/`.

## Geofence resources

| Resource | Access/type | Meaning |
| --- | --- | --- |
| 0 | RW String | Name, at most 31 bytes; defaults to empty |
| 1 | RW Boolean | Enabled; defaults to true |
| 2, 3 | RW Float | Circle center latitude/longitude, WGS84 degrees |
| 4 | RW Float | Circle radius, >0 and <=20,000,000 m |
| 5 | R/Observe Integer | -1 unknown/disabled, 0 outside, 1 inside |
| 6 | R/Observe Time | Evaluated fix UTC seconds; 0 unknown |
| 7 | R/Observe Float | Circle center distance in meters; -1 unavailable or vertex shape |
| 8 | RW Integer | 0 circle (default), 1 rectangle/square, 2 polygon |
| 9 | RW multiple Float | Vertex latitudes, resource instance ID = point ID |
| 10 | RW multiple Float | Vertex longitudes, same point IDs as resource 9 |

Create requires 2/3/4 for circles, or 8/9/10 for vertex shapes. A rectangle
uses two opposite corners aligned with latitude/longitude; equal-sided boxes
are squares within this representation. A polygon has 3..16 ordered points.
Point IDs must be exactly 0..N-1, regardless of wire ordering. Do not repeat the
first vertex to close a polygon. Vertices use latitude strictly between -90 and
90; longitude is -180..180. Circle centers may include poles. NaN/Infinity,
zero-area shapes, duplicate vertices, collinear polygon corners and polygon
self-intersections are rejected. Vertex shapes must span less than 180 degrees
of unwrapped longitude. Antimeridian crossings are supported; pole-enclosing
and world-spanning polygons are outside this model.

The polygon edges are straight in unwrapped WGS84 longitude/latitude space.
Circle distance uses the haversine formula with mean Earth radius 6,371,008.8 m.
Boundary points count as inside. This is a sampled geofence model without
accuracy margins, hysteresis, dwell timers or automatic GPS scheduling.

Every vertex change must replace resources 9 and 10 **in the same Write**, with
matching counts and point IDs. Individual-axis or point writes are rejected so
latitude and longitude can never be silently re-paired. LwM2M partial updates
and resource replacement preserve untouched definition fields; full instance
replacement resets name/enabled and requires complete shape geometry. To change
from a vertex shape to circle, include empty 9/10 arrays plus circle geometry.
Unknown resources return 4.04, writes to state resources return 4.05, invalid
input returns 4.00, duplicate Create returns 4.06, and capacity/storage failure
returns 5.00. Missing instances return 4.04.

All writes are validated in a candidate copy and persisted before RAM/list
mutation. Each endpoint stores a complete versioned binary snapshot with
big-endian IEEE754 coordinates under Zephyr `ezgeofence/definitions` or ESP32
NVS namespace `ezgeofence`, key `definitions`. No GPS fix, derived state or event
history is persisted. Reconnect keeps RAM state; reboot restores definitions
and starts status unknown. Storage load errors leave other device objects
usable and fence writes unavailable, preserving the bad record for diagnosis.
Existing Wi-Fi reset behavior does not erase fence definitions.

## Generic device event interface

`31031` is a **device event reporting interface**, independent of Geofence.
Its scope includes device state, sensors, diagnostics/faults, power and fence
transitions. Chat messages, conversations and interpersonal communication are
outside LwM2M and this interface; no chat resources or messaging APIs are added.

There are 16 fixed, read-only, observable instances (slots 0..15), visible from
boot. Stable event identity is **(category, code)**: code 1 in `system` is
unrelated to code 1 in `geofence`. Producer identifies the module, independently
of whether a LwM2M source object exists. Producers must document stable category,
code, state and payload schemas; do not use display strings as changing IDs.

| Resource | Type | Meaning |
| --- | --- | --- |
| 0 | Integer | Boot-local sequence, 0 empty |
| 1 | Integer | Category-scoped code 1..65535, 0 empty |
| 2 | Integer | Timestamp seconds; interpreted using resource 9 |
| 3 | Objlnk | Optional LwM2M source, meaningful only when resource 10 is true |
| 4 | Integer | Producer-specific state/value; 0 may mean unspecified |
| 5 | String | UTF-8 payload, 0..127 bytes; JSON allowed, not required |
| 6 | Integer | Global overwritten count, identical across slots |
| 7 | String | Category namespace, 1..31 ASCII token bytes |
| 8 | String | Producer/module identity, same token format |
| 9 | Integer | 0 unknown, 1 UTC, 2 boot uptime |
| 10 | Boolean | Whether a LwM2M source is present |

Category and producer use `[a-z][a-z0-9_.-]*`. Code 0, invalid tokens, oversized
payloads, invalid UTF-8, embedded NUL, invalid time/source combinations and NULL
input are rejected without consuming a sequence, changing a slot or notifying
observers. Payload length is explicit: a nonempty payload need not have a NUL
terminator, and a NULL payload is valid only with length 0. A published record
copies all input; caller buffers can be reused immediately. Payload validation
checks Unicode scalar values and rejects overlong encodings and surrogates.

Time basis 0 requires timestamp 0; UTC requires positive Unix seconds; uptime
accepts nonnegative seconds since boot, including 0. A missing UTC clock never
forces a module to invent a wall-clock timestamp. With `has_source=false`, the
wire source is 65535:65535 and resource 10 is false. With `has_source=true`, both
source IDs must be 0..65534 and may identify any LwM2M object/instance, whether
or not it is currently registered locally. No Geofence association is required.
Empty slots have sequence/code/time/state 0, empty category/producer/payload,
time basis 0, source 65535:65535 and `has_source=false`.

All resources are Read/Observe; server Create/Write/Delete are unsupported.
The generic `device_event_publish(ctx, &input)` API is shared by both firmware
platforms. Call on the Wakaama task; other tasks and ISRs must enqueue to that
task before calling. Initialization runs once before client startup, and history
is not reset on network reconnect. A NULL client context is allowed: the record
is retained for the next Read, without attempting notification. This adds a
shared publication boundary, not a new cross-thread queue or sensor scheduler.

For example, a module on the Wakaama thread can report a device status without
any LwM2M source association (illustrative only; no new producer is auto-wired):

```c
#include "device_event.h"
static const char data[] = "{\"status\":\"ready\"}";
const struct device_event_input event = {
    .category = "system", .producer = "diagnostics", .code = 1,
    .time_basis = DEVICE_EVENT_TIME_UPTIME, .timestamp = uptime_seconds,
    .has_source = false, .state = 0,
    .payload = data, .payload_length = sizeof(data) - 1,
};
bool accepted = device_event_publish(ctx, &event);
```

Modules with a corresponding LwM2M resource can set `has_source=true` plus
`source_object` and `source_instance`. Other examples may use `sensor` or `power`
categories with their own documented codes and payloads. These examples are
API usage only; the implementation does not synthesize device faults or
individually wire every sensor. Geofence is the currently connected producer.

An accepted fix that changes a known enabled fence from outside to inside publishes
category `geofence`, producer `geofence`, code 1; inside to outside publishes
code 2. Time basis is UTC. Source is `31030:instance`, state is the
new state, and JSON payload carries triggering `lat`/`lon`. Initial evaluation,
configuration edits, enabling/disabling, failed acquisition, and unchanged
membership do not manufacture crossing events. Configuration edits establish
a new baseline using the cached fix when available. Deleting a fence leaves
already-recorded events intact; the source link may then be dangling.

Sequence increases per boot; the new event occupies `(sequence-1) % 16` and
evicts the oldest at capacity. Consumers sort nonempty slots by sequence and
can detect overwritten history using resource 6. Observe `/31031` or individual
slots/resources through normal Wakaama Observe. Notifications may coalesce;
this ring is bounded recent history, not an acknowledged durable delivery queue.
History resets on reboot, but survives network/context reconnects. No physical
outputs, cloud automation or automatic acquisition are triggered by events.

## Platform integration and requests

On EZ-DEV54, every accepted existing GPS acquisition feeds `geofence_update()`
on the Wakaama thread. GPS power and Execute behavior remain unchanged. The
latest evaluated state remains until the next accepted fix or definition edit;
resource 6 explicitly identifies its sample time. Devices in another hardware
mode and the current EZ-DEV01 build can manage definitions and read Event, but
have no wired GPS input and consequently remain unknown. A future ESP32 GPS
producer should enqueue fixes to its LwM2M task and call the same shared API.

LwM2M Create uses POST to `/31030` (or a single Object Instance TLV with explicit
ID); Delete uses DELETE `/31030/{id}`. Wakaama updates the registration inventory
after successful network Create/Delete. Use the TLV codec on both platforms.
ESP32 also enables SenML JSON; the shared model is codec-independent.

For example, circle resources in SenML JSON (base name adjusted to the target
instance) are:

```json
[{"bn":"/31030/7/","n":"0","vs":"Home"},
 {"n":"2","v":59.3293},{"n":"3","v":18.0686},
 {"n":"4","v":250},{"n":"8","v":0}]
```

A rectangular/square box uses shape 1 and opposite corners:

```json
[{"bn":"/31030/8/","n":"8","v":1},
 {"n":"9/0","v":59.32},{"n":"10/0","v":18.06},
 {"n":"9/1","v":59.33},{"n":"10/1","v":18.08}]
```

A polygon uses shape 2 and ordered point pairs; e.g. `(0,0), (0,2), (2,2),
(2,0)` maps to 9/0=0, 10/0=0; 9/1=0, 10/1=2; 9/2=2, 10/2=2; 9/3=2,
10/3=0. Read/Discover `/31030/{id}` exposes resources and vertex dimensions.

## Local validation

Run `python3 tests/test_geofence.py` and `python3 tests/test_gps.py`.
The first compiles the actual shared models with real Wakaama DM, TLV, SenML,
Discover and Observe code under ASan/UBSan. It checks independent CRUD, atomic
storage failure, reboot restore, paired unsorted vertex IDs, invalid geometry,
antimeridian containment, enter/exit baseline semantics and event ring eviction.
Build each platform locally with `pio run -e ez-dev54` from `firmware/`, or
`pio run -e ez-dev01` from `firmware/esp32/`. These commands do not flash devices.

Validation on 2026-11-28: the 37-test native suite passed, and the final
Geofence regression was rerun after UTF-8/TLV name handling and membership
Observe fixes. Both configured targets compiled and linked with native Ninja:
`mm8108_halow_usb.elf` (ESP-IDF) and `zephyr/zephyr.elf` (Zephyr). The workstation's
PlatformIO wrappers encountered tool issues (`SCons.Tool.FortranCommon` missing
on ESP32; offsets-object dependency generation on nRF54), so a successful
`pio run` is not claimed. nRF54 link usage was FLASH 1,143,196 / 1,425,408 bytes
(80.20%) and RAM 237,744 / 262,144 bytes (90.69%). No device was flashed, and no
runtime hardware behavior was verified.

Generic Event refinement: native regression also verifies unrelated `system`,
`sensor` and `power` categories, the same code in different namespaces, optional
non-Geofence/no-object sources, unknown/UTC/uptime timestamps, copied and
explicit-length UTF-8 payloads, invalid-input atomicity, TLV/SenML round trips,
Observe and ring eviction. The tests publish fixtures in memory only.

After the generic Event refinement, the updated ASan/UBSan model regression
and the three existing GPS tests passed. Both native Ninja targets linked
successfully again. Current nRF54 usage: FLASH 1,143,756 bytes (80.24%), RAM
238,768 bytes (91.08%). Firmware/server Event descriptors match, and generated
server resource types plus the 11-resource model catalogue were validated.
No firmware was flashed or deployed, and no commit or push was performed.
