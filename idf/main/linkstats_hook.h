// Included by lwIP's lwipopts.h (ESP_IDF_LWIP_HOOK_FILENAME, set for the lwip component in
// CMakeLists.txt here): every received TCP segment of a connection goes through
// radio_tcp_inpacket() in radio/linkstats.cpp, which counts out-of-order and repeated segments.
// Plain C types only: this header is read in the middle of lwIP's own option headers.
#pragma once
#include <stdint.h>

struct tcp_pcb;
struct tcp_hdr;
struct pbuf;

#ifdef __cplusplus
extern "C" {
#endif
int8_t radio_tcp_inpacket(struct tcp_pcb* pcb, struct tcp_hdr* hdr, uint16_t optlen, uint16_t opt1len, uint8_t* opt2,
                          struct pbuf* p);
#ifdef __cplusplus
}
#endif

#define LWIP_HOOK_TCP_INPACKET_PCB radio_tcp_inpacket
