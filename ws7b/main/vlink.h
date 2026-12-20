#pragma once
#include "vehicle.h"
#ifdef EX30_GX784
#include "traffic.h"
void vlink_traffic_request(bool start);
void vlink_traffic_status(uint8_t out[TR_REPORT_SIZE]);
#endif
// Opt-in on the R3. Store a peer only after a valid speed response. An empty
// record leaves the scanner idle until the driver asks to connect.
typedef struct { uint8_t version, type, address[6]; } vlink_peer_t;
void vlink_restore(const vlink_peer_t *peer);
bool vlink_take_change(vlink_peer_t *peer);
void vlink_ready(uint8_t type);
void vlink_reset(void);
void vlink_toggle(void);
void vlink_request(bool connect);
link_t vlink_read(vehicle_t *data, int64_t now, link_info_t *info);
