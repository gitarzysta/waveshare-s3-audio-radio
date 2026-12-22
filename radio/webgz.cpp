#include "webgz.h"

#include <esp_heap_caps.h>
#include <miniz.h>  // tinfl_decompress z ROM (esp_rom/include/miniz.h)

namespace webgz {
namespace {

constexpr size_t GZ_HEADER = 10;   // generator pisze nagłówek bez nazwy pliku i pól dodatkowych
constexpr size_t GZ_TRAILER = 8;   // CRC32 i długość

// Dane deflate z pliku gzip; false, gdy nagłówek nie jest tym, który pisze generator.
bool deflateData(const Asset& a, const uint8_t*& data, size_t& size) {
  if (a.gzLen < GZ_HEADER + GZ_TRAILER || a.gz[0] != 0x1f || a.gz[1] != 0x8b || a.gz[2] != 8 || a.gz[3] != 0)
    return false;
  data = a.gz + GZ_HEADER;
  size = a.gzLen - GZ_HEADER - GZ_TRAILER;
  return true;
}

void* allocPreferPsram(size_t size) {
  void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : malloc(size);
}

bool acceptsGzip(WebServer& server) {
  String ae = server.header(ACCEPT_ENCODING);
  ae.toLowerCase();
  int at = ae.indexOf("gzip");
  if (at < 0) return false;
  // „gzip;q=0” znaczy „nie chcę gzip”
  int end = ae.indexOf(',', at);
  String item = ae.substring(at, end < 0 ? ae.length() : end);
  item.replace(" ", "");
  int q = item.indexOf(";q=");
  return q < 0 || item.substring(q + 3).toFloat() > 0;
}

}  // namespace

void send(WebServer& server, int code, const char* type, const Asset& a) {
  server.sendHeader("Vary", ACCEPT_ENCODING);
  if (acceptsGzip(server)) {
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(code, type, (PGM_P)a.gz, a.gzLen);
    return;
  }
  const uint8_t* in;
  size_t inLeft;
  auto* dict = (uint8_t*)allocPreferPsram(TINFL_LZ_DICT_SIZE);
  auto* inf = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
  if (!deflateData(a, in, inLeft) || !dict || !inf) {
    free(dict);
    free(inf);
    server.send(503, "text/plain", "out of memory");
    return;
  }
  tinfl_init(inf);
  server.setContentLength(a.len);
  server.send(code, type, "");
  size_t ofs = 0, sent = 0;
  for (;;) {
    size_t inSize = inLeft, outSize = TINFL_LZ_DICT_SIZE - ofs;
    tinfl_status st = tinfl_decompress(inf, in, &inSize, dict, dict + ofs, &outSize, 0);
    in += inSize;
    inLeft -= inSize;
    if (outSize) server.sendContent((const char*)dict + ofs, outSize);
    sent += outSize;
    ofs = (ofs + outSize) & (TINFL_LZ_DICT_SIZE - 1);
    if (st != TINFL_STATUS_HAS_MORE_OUTPUT) {
      if (st != TINFL_STATUS_DONE || sent != a.len) log_e("inflate: status %d, %u z %u B", (int)st, sent, a.len);
      break;  // przy błędzie klient dostaje krótszą treść niż Content-Length i widzi zerwane połączenie
    }
  }
  free(inf);
  free(dict);
}

char* inflate(const Asset& a) {
  const uint8_t* in;
  size_t inSize;
  if (!deflateData(a, in, inSize)) return nullptr;
  auto* out = (char*)allocPreferPsram(a.len + 1);
  auto* inf = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
  size_t outSize = a.len;
  tinfl_status st = TINFL_STATUS_FAILED;
  if (out && inf) {
    tinfl_init(inf);
    st = tinfl_decompress(inf, in, &inSize, (uint8_t*)out, (uint8_t*)out, &outSize,
                          TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  }
  free(inf);
  if (st != TINFL_STATUS_DONE || outSize != a.len) {
    free(out);
    return nullptr;
  }
  out[a.len] = 0;
  return out;
}

}  // namespace webgz
