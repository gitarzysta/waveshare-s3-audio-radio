#include "linkstats.h"

#ifdef RADIO_IDF_BUILD
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include "lwip/netif.h"
#include "lwip/tcp.h"
#include "lwip/prot/tcp.h"

namespace {
constexpr uint16_t WEB_PORT = 80;  // serwer strony radia; jego ruch nie mówi nic o strumieniu
volatile uint32_t segCount, oooCount, gapCount, dupCount;
// Koniec najdalszego segmentu, jaki przyszedł w ostatnio widzianym połączeniu (wątek tcpip, bez blokad).
// Śledzone jest tylko jedno połączenie naraz: segment innego połączenia (np. sprawdzanie aktualizacji
// w trakcie grania) zeruje ten stan, więc otwarta wtedy dziura w strumieniu policzy się drugi raz.
const tcp_pcb* lastPcb;
constexpr uint32_t MAX_AHEAD = 2 * TCP_WND;  // TCP_WND z lwipopts (okno odbioru)
uint32_t furthestEnd;

volatile uint32_t rxUni, rxMulti, rxBcast;
struct netif* sta = nullptr;
netif_input_fn realInput = nullptr;

// Wstawiona w miejsce funkcji input interfejsu stacji: sterownik Wi-Fi woła ją dla każdej odebranej
// ramki. Ramka zaczyna się od adresu docelowego; najmłodszy bit pierwszego bajtu = adres grupowy.
err_t countInput(struct pbuf* p, struct netif* inp) {
  if (p->len >= 6) {
    const uint8_t* dst = (const uint8_t*)p->payload;
    if (!(dst[0] & 1)) rxUni = rxUni + 1;
    else if ((dst[0] & dst[1] & dst[2] & dst[3] & dst[4] & dst[5]) == 0xFF) rxBcast = rxBcast + 1;
    else rxMulti = rxMulti + 1;
  }
  return realInput(p, inp);
}

// Interfejs stacji powstaje dopiero z Wi-Fi (i od nowa po zmianie trybu), więc tick() próbuje co próbkę.
void hookStation() {
  esp_netif_t* handle = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  struct netif* nif = handle ? (struct netif*)esp_netif_get_netif_impl(handle) : nullptr;
  if (!nif || !nif->input || nif->input == countInput) return;
  sta = nif;
  realInput = nif->input;
  nif->input = countInput;
}
}  // namespace

// Haczyk LWIP_HOOK_TCP_INPACKET_PCB (idf/main/linkstats_hook.h): lwIP woła go w wątku tcpip dla
// każdego odebranego segmentu połączenia, zanim go przetworzy, więc rcv_nxt to jeszcze numer, na
// który TCP czeka. Nigdy nie odrzuca segmentu.
extern "C" int8_t radio_tcp_inpacket(struct tcp_pcb* pcb, struct tcp_hdr* hdr, uint16_t, uint16_t, uint8_t*, struct pbuf* p) {
  // Dla gniazd nasłuchujących lwIP podaje tu tcp_pcb_listen (bez rcv_nxt): stan sprawdzamy najpierw.
  if (pcb->state != ESTABLISHED || p->tot_len == 0 || pcb->local_port == WEB_PORT) return ERR_OK;
  segCount = segCount + 1;
  // Numery są już w kolejności bajtów procesora (tcp_input zamienia je przed wywołaniem).
  uint32_t seq = hdr->seqno, end = seq + p->tot_len;
  // Inne połączenie (albo nowe pod tym samym adresem pcb, z innymi numerami): liczymy od nowa.
  // Najdalszy segment nie może być za rcv_nxt ani dalej niż okno odbioru przed nim.
  if (pcb != lastPcb || furthestEnd - pcb->rcv_nxt > MAX_AHEAD) {
    lastPcb = pcb;
    furthestEnd = pcb->rcv_nxt;
  }
  int32_t ahead = (int32_t)(seq - pcb->rcv_nxt);
  if (ahead > 0) {
    oooCount = oooCount + 1;
    // Dziura liczy się raz: tylko gdy segment zaczyna się dalej niż wszystko, co dotąd przyszło.
    // Kolejne segmenty za tą samą dziurą (i spóźnione, przestawione) już jej nie liczą, więc jeden
    // zgubiony pakiet, a za nim 40 następnych, to jedna strata. Nie zależy to od tego, ile segmentów
    // lwIP zatrzyma w kolejce poza kolejnością (TCP_OOSEQ_MAX_PBUFS).
    if ((int32_t)(seq - furthestEnd) > 0) gapCount = gapCount + 1;
  } else if (ahead < 0)
    dupCount = dupCount + 1;  // całość albo początek już był
  if ((int32_t)(end - furthestEnd) > 0) furthestEnd = end;
  return ERR_OK;
}

namespace linkstats {
bool available() { return true; }
Counts total() {
  Counts c;
  c.segs = segCount;
  c.ooo = oooCount;
  c.gaps = gapCount;
  c.dup = dupCount;
  return c;
}
Frames rxTotal() {
  Frames f;
  f.uni = rxUni;
  f.multi = rxMulti;
  f.bcast = rxBcast;
  return f;
}
}  // namespace linkstats

#else

namespace linkstats {
bool available() { return false; }
Counts total() { return Counts(); }
Frames rxTotal() { return Frames(); }
}  // namespace linkstats

#endif

namespace linkstats {

namespace {
constexpr uint32_t SAMPLE_MS = 10000;
constexpr int SAMPLES = 7;  // 6 odstępów po 10 s = minuta
Counts ring[SAMPLES];
Frames rxRing[SAMPLES];
int head = 0, filled = 0;
uint32_t lastSampleMs = 0;
}  // namespace

void tick() {
  if (!available() || (filled && millis() - lastSampleMs < SAMPLE_MS)) return;
  lastSampleMs = millis();
#ifdef RADIO_IDF_BUILD
  hookStation();
#endif
  ring[head] = total();
  rxRing[head] = rxTotal();
  head = (head + 1) % SAMPLES;
  if (filled < SAMPLES) filled++;
}

Counts lastMinute() {
  Counts now = total(), d;
  if (!filled) return d;
  const Counts& old = ring[filled < SAMPLES ? 0 : head];  // najstarsza próbka
  d.segs = now.segs - old.segs;
  d.ooo = now.ooo - old.ooo;
  d.gaps = now.gaps - old.gaps;
  d.dup = now.dup - old.dup;
  return d;
}

Frames rxLastMinute() {
  Frames now = rxTotal(), d;
  if (!filled) return d;
  const Frames& old = rxRing[filled < SAMPLES ? 0 : head];  // najstarsza próbka
  d.uni = now.uni - old.uni;
  d.multi = now.multi - old.multi;
  d.bcast = now.bcast - old.bcast;
  return d;
}

}  // namespace linkstats
