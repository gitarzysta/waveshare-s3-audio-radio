#include "catchall.h"

#include <Arduino.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>

namespace catchall {
namespace {

// Ramki na interfejsie hotspotu są ethernetowe: 14 bajtów nagłówka, potem IPv4.
constexpr size_t ETH_LEN = 14;
constexpr uint8_t PROTO_TCP = 6, PROTO_UDP = 17;

// Kto (adres i port telefonu) pisał pod jaki obcy adres: po tym odpowiedź dostaje właściwego nadawcę.
struct Flow {
  uint32_t client = 0;  // adresy w kolejności sieciowej, jak w pakiecie
  uint32_t target = 0;
  uint16_t clientPort = 0;
  uint8_t proto = 0;
};
constexpr int FLOWS = 48;
Flow flows[FLOWS];
int nextFlow = 0;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;  // wejście idzie z zadania Wi-Fi, wyjście z zadania lwIP

struct netif* ap = nullptr;
netif_input_fn realInput = nullptr;
netif_linkoutput_fn realOutput = nullptr;

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
void wr16(uint8_t* p, uint16_t v) {
  p[0] = v >> 8;
  p[1] = v & 0xFF;
}

// Poprawka sumy kontrolnej po zmianie 32-bitowego pola (RFC 1624): HC' = ~(~HC + ~m + m').
void fixSum(uint8_t* sum, const uint8_t* oldAddr, const uint8_t* newAddr) {
  uint32_t s = (uint16_t)~rd16(sum);
  for (int i = 0; i < 4; i += 2) s += (uint16_t)~rd16(oldAddr + i) + rd16(newAddr + i);
  while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
  wr16(sum, (uint16_t)~s);
}

// Podmienia adres (pole w nagłówku IP) i poprawia sumy IP oraz TCP/UDP. ip = początek nagłówka IP.
void setAddr(uint8_t* ip, size_t ipLen, size_t field, uint32_t addr, size_t avail) {
  uint8_t old[4], now[4];
  memcpy(old, ip + field, 4);
  memcpy(now, &addr, 4);
  uint8_t proto = ip[9];
  size_t sumAt = ipLen + (proto == PROTO_TCP ? 16 : 6);
  bool firstFragment = (rd16(ip + 6) & 0x1FFF) == 0;  // tylko pierwszy fragment ma nagłówek TCP/UDP
  if (firstFragment && sumAt + 2 <= avail) {
    uint8_t* sum = ip + sumAt;
    bool udpNoSum = proto == PROTO_UDP && sum[0] == 0 && sum[1] == 0;  // UDP bez sumy zostaje bez sumy
    if (!udpNoSum) {
      fixSum(sum, old, now);
      if (proto == PROTO_UDP && sum[0] == 0 && sum[1] == 0) sum[0] = sum[1] = 0xFF;
    }
  }
  fixSum(ip + 10, old, now);
  memcpy(ip + field, now, 4);
}

// Nagłówek IPv4 z TCP albo UDP w pierwszym kawałku bufora? Zwraca początek nagłówka IP i jego długość.
uint8_t* ipHeader(struct pbuf* p, size_t& ipLen) {
  if (!p || p->len < ETH_LEN + 20 + 8) return nullptr;
  uint8_t* f = (uint8_t*)p->payload;
  if (rd16(f + 12) != 0x0800) return nullptr;
  uint8_t* ip = f + ETH_LEN;
  if ((ip[0] >> 4) != 4) return nullptr;
  ipLen = (ip[0] & 0x0F) * 4;
  if (ipLen < 20 || p->len < ETH_LEN + ipLen + 8) return nullptr;
  if (ip[9] != PROTO_TCP && ip[9] != PROTO_UDP) return nullptr;
  return ip;
}

err_t input(struct pbuf* p, struct netif* inp) {
  size_t ipLen;
  uint8_t* ip = ipHeader(p, ipLen);
  if (ip) {
    uint32_t me = netif_ip4_addr(inp)->addr, mask = netif_ip4_netmask(inp)->addr, src, dst;
    memcpy(&src, ip + 12, 4);
    memcpy(&dst, ip + 16, 4);
    bool fromGuest = (src & mask) == (me & mask) && src != me;
    bool foreign = dst != me && (dst & mask) != (me & mask) && (ip[16] < 224);  // nie multicast/broadcast
    if (fromGuest && foreign) {
      uint16_t port = rd16(ip + ipLen);
      portENTER_CRITICAL(&lock);
      Flow* f = nullptr;
      for (Flow& x : flows) {
        if (x.client == src && x.clientPort == port && x.proto == ip[9]) f = &x;
      }
      if (!f) {
        f = &flows[nextFlow];
        nextFlow = (nextFlow + 1) % FLOWS;
      }
      *f = {src, dst, port, ip[9]};
      portEXIT_CRITICAL(&lock);
      setAddr(ip, ipLen, 16, me, p->len - ETH_LEN);
    }
  }
  return realInput(p, inp);
}

err_t output(struct netif* nif, struct pbuf* p) {
  size_t ipLen;
  uint8_t* ip = ipHeader(p, ipLen);
  if (ip) {
    uint32_t me = netif_ip4_addr(nif)->addr, src, dst, target = 0;
    memcpy(&src, ip + 12, 4);
    memcpy(&dst, ip + 16, 4);
    if (src == me) {
      uint16_t port = rd16(ip + ipLen + 2);
      portENTER_CRITICAL(&lock);
      for (const Flow& x : flows) {
        if (x.client == dst && x.clientPort == port && x.proto == ip[9]) target = x.target;
      }
      portEXIT_CRITICAL(&lock);
      // Nagłówek IP i sumę TCP stos przy każdym wysłaniu (także ponownym) zapisuje od nowa, więc
      // zmiana w buforze nie zostaje na później.
      if (target) setAddr(ip, ipLen, 12, target, p->len - ETH_LEN);
    }
  }
  return realOutput(nif, p);
}

}  // namespace

void begin() {
  if (ap) return;
  esp_netif_t* handle = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  struct netif* nif = handle ? (struct netif*)esp_netif_get_netif_impl(handle) : nullptr;
  if (!nif || !nif->input || !nif->linkoutput) {
    Serial.println("Hotspot: brak interfejsu, obce adresy nie będą obsługiwane");
    return;
  }
  ap = nif;
  realInput = nif->input;
  realOutput = nif->linkoutput;
  nif->input = input;
  nif->linkoutput = output;
}

}  // namespace catchall
