// Audio engine of the ESP-IDF build; see Audio.h.
//
// Three tasks take part:
//  - the caller's task (the sketch's audio task) runs connecttohost()/connecttoFS()/stopSong();
//    connecting blocks there, as it did in the library,
//  - "audio_net" reads the stream, the HLS segments or the file into the input buffer,
//  - "audio_dec" decodes from the input buffer and writes to I2S.
// A session is alive while sRun is set and sGen has not moved on; stopSong() ends it and waits
// until both tasks are idle, so the session data is never touched by two tasks at once.
#include "Audio.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>

#include "driver/i2s_std.h"
#include "esp_aac_dec.h"
#include "esp_crt_bundle.h"
#include "impl/esp_m4a_dec.h"
#include "impl/esp_ts_dec.h"
#include "esp_ae_eq.h"
#include "esp_ae_rate_cvt.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_simple_dec.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_dsp.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_tls.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "lwip/sockets.h"

__attribute__((weak)) void audio_process_i2s(int32_t*, int16_t, bool*) {}

namespace {

constexpr size_t   IN_BUF_SIZE = 655350;    // input buffer in PSRAM, the size the library used
constexpr uint32_t OUT_RATE = 48000;        // the codec is set up once for 48 kHz
constexpr int      CONNECT_TIMEOUT_MS = 6000;
constexpr int      READ_TIMEOUT_MS = 500;   // one socket read; keeps the tasks responsive to stop
constexpr uint32_t LOST_AFTER_MS = 10000;   // no data for this long = stream lost
constexpr int32_t  SLOW_HOLE_MS = 300;      // this much silence from a starved decoder = "slow stream"
constexpr size_t   PREBUFFER = 16 * 1024;   // bytes to collect before the first sound (more for a known high bitrate)...
constexpr uint32_t PREBUFFER_MS = 2500;     // ...but not longer than this
constexpr uint32_t REBUFFER_MS = 4000;      // longest wait for a new reserve after the buffer ran dry
constexpr size_t   PLAYLIST_MAX = 64 * 1024;
constexpr int      BLOCK_FRAMES = 256;      // frames written to I2S at once (one DMA buffer)
const char*        USER_AGENT = "VLC/3.0.21 LibVLC/3.0.21";  // StreamTheWorld refuses unknown agents

const char* EVENT_NAMES[] = {"info", "id3data", "eof", "station_name", "icy_description", "streamtitle",
                             "bitrate (b/s)", "icy_url", "icy_logo", "genre", "lasthost", "cover_image",
                             "lyrics", "log", "VU", "BANDS"};

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

// ---------------------------------------------------------------- shared state

Audio*               sSelf = nullptr;
i2s_chan_handle_t    sTx = nullptr;
StreamBufferHandle_t sIn = nullptr;
SemaphoreHandle_t    sEventLock = nullptr;
TaskHandle_t         sNetTask = nullptr, sDecTask = nullptr;
SemaphoreHandle_t    sNetStart = nullptr, sDecStart = nullptr;  // not task notifications: stream buffers use those

std::atomic<uint32_t> sGen{0};
std::atomic<bool>     sRun{false}, sNetBusy{false}, sDecBusy{false}, sNetEos{false};
std::atomic<uint32_t> sGaps{0}, sGapMs{0};  // holes in the sound since start: how many reports, how long in all
std::atomic<bool>     sReannounce{false};  // after a reconnect: report rate and bitrate again

std::atomic<float>       sGain{0.0f};
std::atomic<int>         sTone[3];
std::atomic<bool>        sToneDirty{true};
std::atomic<const char*> sCodec{"unknown"};
std::atomic<uint32_t>    sBitrate{0}, sRate{0};
std::atomic<uint8_t>     sChannels{0}, sBits{0};

bool alive(uint32_t gen) { return sRun.load() && sGen.load() == gen; }

enum class Kind { None, Stream, Hls, File };

// ---------------------------------------------------------------- events

void emit(Audio::event_t e, const char* text) {
    if (!Audio::audio_info_callback) return;
    Audio::msg_t m;
    m.msg = text;
    m.s = EVENT_NAMES[e];
    m.e = e;
    xSemaphoreTake(sEventLock, portMAX_DELAY);
    Audio::audio_info_callback(m);
    xSemaphoreGive(sEventLock);
}

void emitf(Audio::event_t e, const char* fmt, ...) {
    char    text[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    emit(e, text);
}

void emitVec(Audio::event_t e, const std::vector<uint32_t>& v1, const std::vector<uint32_t>& v2 = {}) {
    if (!Audio::audio_info_callback) return;
    Audio::msg_t m;
    m.s = EVENT_NAMES[e];
    m.e = e;
    m.vec1 = v1;
    m.vec2 = v2;
    xSemaphoreTake(sEventLock, portMAX_DELAY);
    Audio::audio_info_callback(m);
    xSemaphoreGive(sEventLock);
}

// Stations send text as UTF-8 or as Latin-1; Latin-1 would show as garbage on the page.
std::string toUtf8(const std::string& in) {
    const unsigned char* s = (const unsigned char*)in.data();
    size_t               n = in.size();
    bool                 utf8 = true;
    for (size_t i = 0; i < n && utf8;) {
        unsigned char b = s[i];
        int           follow = b < 0x80 ? 0 : (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
        if (follow < 0 || i + follow >= n + (follow == 0)) utf8 = false;
        for (int k = 1; utf8 && k <= follow; k++)
            if ((s[i + k] & 0xC0) != 0x80) utf8 = false;
        i += follow + 1;
    }
    if (utf8) return in;
    std::string out;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < 0x80) {
            out += (char)s[i];
        } else {
            out += (char)(0xC0 | (s[i] >> 6));
            out += (char)(0x80 | (s[i] & 0x3F));
        }
    }
    return out;
}

// ---------------------------------------------------------------- URLs

struct Url {
    bool        tls = false;
    std::string host;
    int         port = 80;
    std::string path;
};

bool parseUrl(const std::string& u, Url& out) {
    size_t p;
    if (u.compare(0, 6, "icy://") == 0) return parseUrl("http" + u.substr(3), out);    // some redirects
    if (u.compare(0, 7, "icyx://") == 0) return parseUrl("https" + u.substr(4), out);  // use these names
    if (u.compare(0, 7, "http://") == 0) {
        out.tls = false;
        p = 7;
    } else if (u.compare(0, 8, "https://") == 0) {
        out.tls = true;
        p = 8;
    } else {
        return false;
    }
    size_t      end = u.find_first_of("/?#", p);
    std::string hostport = u.substr(p, end == std::string::npos ? std::string::npos : end - p);
    size_t      at = hostport.rfind('@');
    if (at != std::string::npos) hostport.erase(0, at + 1);
    size_t colon = hostport.rfind(':');
    out.port = out.tls ? 443 : 80;
    if (colon != std::string::npos && hostport.find(']') == std::string::npos) {
        out.port = atoi(hostport.c_str() + colon + 1);
        hostport.erase(colon);
    }
    out.host = hostport;
    out.path = end == std::string::npos ? "/" : u.substr(end);
    if (out.path[0] != '/') out.path = "/" + out.path;
    size_t hash = out.path.find('#');
    if (hash != std::string::npos) out.path.erase(hash);
    for (size_t i = 0; i < out.path.size(); i++)  // a raw space would end the request line
        if (out.path[i] == ' ') out.path.replace(i, 1, "%20");
    return !out.host.empty() && out.port > 0;
}

std::string resolveUrl(const std::string& base, const std::string& ref) {
    if (ref.find("://") != std::string::npos && ref.find("://") < 6) return ref;  // absolute
    size_t schemeEnd = base.find("://");
    if (schemeEnd == std::string::npos) return ref;
    if (ref.compare(0, 2, "//") == 0) return base.substr(0, schemeEnd + 1) + ref;
    size_t hostEnd = base.find_first_of("/?#", schemeEnd + 3);
    std::string origin = base.substr(0, hostEnd);
    if (!ref.empty() && ref[0] == '/') return origin + ref;
    std::string path = hostEnd == std::string::npos ? "/" : base.substr(hostEnd);
    size_t      q = path.find_first_of("?#");
    if (q != std::string::npos) path.erase(q);
    size_t slash = path.rfind('/');
    path = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
    return origin + path + ref;
}

bool endsWith(const std::string& s, const char* suffix) {
    size_t n = strlen(suffix);
    return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, suffix) == 0;
}

std::string pathOnly(const std::string& url) {
    size_t q = url.find_first_of("?#");
    return q == std::string::npos ? url : url.substr(0, q);
}

// ---------------------------------------------------------------- HTTP connection

std::string sUnverifiedHost;  // the last host whose certificate did not pass the check

// A small HTTP client on esp_tls. esp_http_client is not used because old Shoutcast servers
// answer "ICY 200 OK", which its parser rejects, and because reads need a short timeout.
struct Conn {
    esp_tls_t*  tls = nullptr;
    bool        plain = true;
    uint8_t     rb[2048];
    int         rpos = 0, rlen = 0;
    std::string line;
    bool        chunked = false;
    int         chunkState = 0;  // 0 = size line, 1 = data, 2 = line end after data
    long        chunkLeft = 0;
    long long   remaining = -1;  // body bytes left when Content-Length is known
    bool        complete = false;  // the body ended where the server said it would
    int         status = 0;
    int         metaint = 0, icyBr = 0;
    std::string location, ctype, icyName, icyDesc, icyGenre, icyUrl;

    ~Conn() { close(); }

    void close() {
        if (tls) esp_tls_conn_destroy(tls);
        tls = nullptr;
    }

    // > 0 bytes, 0 = nothing within READ_TIMEOUT_MS, -1 = closed or failed
    int rawRead(uint8_t* b, int n) {
        if (!tls) return -1;
        int r = esp_tls_conn_read(tls, b, n);
        if (r > 0) return r;
        if (r == 0) return -1;
        if (plain) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
        return (r == ESP_TLS_ERR_SSL_WANT_READ || r == ESP_TLS_ERR_SSL_WANT_WRITE || r == ESP_TLS_ERR_SSL_TIMEOUT) ? 0 : -1;
    }

    int take(uint8_t* b, int n) {
        if (rpos < rlen) {
            int k = std::min(n, rlen - rpos);
            memcpy(b, rb + rpos, k);
            rpos += k;
            return k;
        }
        return rawRead(b, n);
    }

    // 1 = `line` holds a complete line, 0 = timeout, -1 = closed
    int getLine() {
        for (;;) {
            while (rpos < rlen) {
                char c = (char)rb[rpos++];
                if (c == '\n') {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    return 1;
                }
                if (line.size() < 1024) line += c;
            }
            int r = rawRead(rb, sizeof(rb));
            if (r <= 0) return r;
            rpos = 0;
            rlen = r;
        }
    }

    bool open(const std::string& url) {
        close();
        Url u;
        if (!parseUrl(url, u)) return false;
        plain = !u.tls;
        // Certificates are checked against the built-in bundle. A station whose certificate does
        // not pass (expired, incomplete chain) is still played, as the library played it, but
        // only after the checked attempt failed, and it says so. The host is remembered so
        // that a reconnect does not try twice.
        bool connected = false;
        for (int attempt = 0; attempt < 2 && !connected; attempt++) {
            bool          verify = !plain && attempt == 0 && u.host != sUnverifiedHost;
            esp_tls_cfg_t cfg = {};
            cfg.timeout_ms = CONNECT_TIMEOUT_MS;
            cfg.is_plain_tcp = plain;
            if (verify) cfg.crt_bundle_attach = esp_crt_bundle_attach;
            tls = esp_tls_init();
            if (!tls) return false;
            connected = esp_tls_conn_new_sync(u.host.c_str(), u.host.size(), u.port, &cfg, tls) == 1;
            if (connected) break;
            int tlsError = 0, tlsFlags = 0;
            esp_tls_error_handle_t h = nullptr;
            if (esp_tls_get_error_handle(tls, &h) == ESP_OK && h) esp_tls_get_and_clear_last_error(h, &tlsError, &tlsFlags);
            bool certificate = tlsFlags != 0 || tlsError == -0x2700;  // MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
            close();
            if (!verify || !certificate) return false;  // not a certificate problem: no second try
            sUnverifiedHost = u.host;
            emitf(Audio::evt_info, "certificate of %s not verified", u.host.c_str());
        }
        if (!connected) return false;
        int fd = -1;
        if (esp_tls_get_conn_sockfd(tls, &fd) == ESP_OK && fd >= 0) {
            struct timeval tv = {READ_TIMEOUT_MS / 1000, (READ_TIMEOUT_MS % 1000) * 1000};
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        }
        bool        defaultPort = u.port == (u.tls ? 443 : 80);
        std::string req = "GET " + u.path + " HTTP/1.1\r\nHost: " + u.host;
        if (!defaultPort) req += ":" + std::to_string(u.port);
        req += std::string("\r\nUser-Agent: ") + USER_AGENT + "\r\nAccept: */*\r\nIcy-MetaData: 1\r\nConnection: close\r\n\r\n";
        for (size_t sent = 0; sent < req.size();) {
            int w = esp_tls_conn_write(tls, req.data() + sent, req.size() - sent);
            if (w == ESP_TLS_ERR_SSL_WANT_READ || w == ESP_TLS_ERR_SSL_WANT_WRITE) continue;
            if (w <= 0) {
                close();
                return false;
            }
            sent += w;
        }
        rpos = rlen = 0;
        line.clear();
        complete = false;
        chunked = false;
        chunkState = 0;
        chunkLeft = 0;
        remaining = -1;
        status = metaint = icyBr = 0;
        location = ctype = icyName = icyDesc = icyGenre = icyUrl = "";
        uint32_t start = nowMs();
        bool     first = true;
        for (;;) {
            int r = getLine();
            if (r < 0 || (r == 0 && nowMs() - start > (uint32_t)CONNECT_TIMEOUT_MS)) {
                close();
                return false;
            }
            if (r == 0) continue;
            if (first) {
                // "HTTP/1.1 200 OK" or "ICY 200 OK"
                size_t sp = line.find(' ');
                status = sp == std::string::npos ? 0 : atoi(line.c_str() + sp + 1);
                first = false;
            } else if (line.empty()) {
                break;
            } else {
                size_t colon = line.find(':');
                if (colon != std::string::npos) {
                    std::string key = line.substr(0, colon);
                    size_t      v = line.find_first_not_of(" \t", colon + 1);
                    std::string val = v == std::string::npos ? "" : line.substr(v);
                    const char* k = key.c_str();
                    if (!strcasecmp(k, "location")) location = val;
                    else if (!strcasecmp(k, "content-type")) ctype = val;
                    else if (!strcasecmp(k, "content-length")) remaining = atoll(val.c_str());
                    else if (!strcasecmp(k, "transfer-encoding")) chunked = strcasestr(val.c_str(), "chunked") != nullptr;
                    else if (!strcasecmp(k, "icy-metaint")) metaint = atoi(val.c_str());
                    else if (!strcasecmp(k, "icy-br")) icyBr = atoi(val.c_str());
                    else if (!strcasecmp(k, "icy-name")) icyName = toUtf8(val);
                    else if (!strcasecmp(k, "icy-description")) icyDesc = toUtf8(val);
                    else if (!strcasecmp(k, "icy-genre")) icyGenre = toUtf8(val);
                    else if (!strcasecmp(k, "icy-url")) icyUrl = val;
                }
            }
            line.clear();
        }
        line.clear();
        if (chunked) remaining = -1;
        return true;
    }

    // Body bytes: > 0, 0 = timeout, -1 = end of body or connection closed
    int read(uint8_t* b, int n) {
        if (!chunked) {
            if (remaining == 0) {
                complete = true;
                return -1;
            }
            if (remaining > 0 && n > remaining) n = (int)remaining;
            int r = take(b, n);
            if (r > 0 && remaining > 0) remaining -= r;
            return r;
        }
        for (;;) {
            if (chunkState == 1) {
                if (chunkLeft == 0) {
                    chunkState = 2;
                    continue;
                }
                int r = take(b, (int)std::min<long>(n, chunkLeft));
                if (r > 0) chunkLeft -= r;
                return r;
            }
            int r = getLine();
            if (r <= 0) return r;
            if (chunkState == 2) {
                chunkState = 0;
            } else {
                chunkLeft = strtol(line.c_str(), nullptr, 16);
                if (chunkLeft <= 0) {
                    complete = chunkLeft == 0;
                    return -1;
                }
                chunkState = 1;
            }
            line.clear();
        }
    }
};

// Opens url and follows redirects; url ends up as the address that answered.
bool openFollow(Conn& c, std::string& url) {
    for (int hop = 0; hop < 6; hop++) {
        if (!c.open(url)) return false;
        if (c.status >= 300 && c.status < 400 && !c.location.empty()) {
            url = resolveUrl(url, c.location);
            continue;
        }
        return c.status >= 200 && c.status < 300;
    }
    return false;
}

// Reads the rest of the body as text (playlists).
bool readAll(Conn& c, std::string& out, size_t limit, uint32_t timeoutMs) {
    out.clear();
    uint8_t  buf[512];
    uint32_t last = nowMs();
    for (;;) {
        int r = c.read(buf, sizeof(buf));
        if (r < 0) return true;
        if (r == 0) {
            if (nowMs() - last > timeoutMs) return !out.empty();
            continue;
        }
        last = nowMs();
        if (out.size() + r > limit) return true;
        out.append((const char*)buf, r);
    }
}

// Calls fn for every line without its line end and surrounding spaces.
template <typename F>
void forLines(const std::string& text, F fn) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t      end = text.find('\n', pos);
        std::string l = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        pos = end == std::string::npos ? text.size() : end + 1;
        size_t a = l.find_first_not_of(" \t\r");
        size_t b = l.find_last_not_of(" \t\r");
        if (a == std::string::npos) continue;
        fn(l.substr(a, b - a + 1));
    }
}

// ---------------------------------------------------------------- session

struct Session {
    Kind        kind = Kind::None;
    std::string url;       // stream: the address that answered; HLS: the media playlist; file: the path
    std::string name;      // what evt_eof reports
    Conn        conn;      // stream: the open connection
    FILE*       file = nullptr;
    int         typeHint = ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
};
Session S;

int typeFromContentType(const std::string& ct) {
    const char* c = ct.c_str();
    if (strcasestr(c, "mpeg") && !strcasestr(c, "mpegurl")) return ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
    if (strcasestr(c, "aac")) return ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;
    if (strcasestr(c, "ogg") || strcasestr(c, "opus")) return ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
    if (strcasestr(c, "flac")) return ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC;
    if (strcasestr(c, "wav")) return ESP_AUDIO_SIMPLE_DEC_TYPE_WAV;
    if (strcasestr(c, "mp2t")) return ESP_AUDIO_SIMPLE_DEC_TYPE_TS;
    if (strcasestr(c, "mp4") || strcasestr(c, "m4a")) return ESP_AUDIO_SIMPLE_DEC_TYPE_M4A;
    return ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
}

int typeFromName(const std::string& name) {
    std::string p = pathOnly(name);
    if (endsWith(p, ".mp3")) return ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
    if (endsWith(p, ".aac")) return ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;
    if (endsWith(p, ".ogg") || endsWith(p, ".opus") || endsWith(p, ".oga")) return ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
    if (endsWith(p, ".flac")) return ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC;
    if (endsWith(p, ".wav")) return ESP_AUDIO_SIMPLE_DEC_TYPE_WAV;
    if (endsWith(p, ".ts")) return ESP_AUDIO_SIMPLE_DEC_TYPE_TS;
    if (endsWith(p, ".m4a") || endsWith(p, ".mp4")) return ESP_AUDIO_SIMPLE_DEC_TYPE_M4A;
    return ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
}

// The first bytes say more than the server's Content-Type.
int typeFromData(const uint8_t* d, size_t n) {
    if (n >= 4 && !memcmp(d, "OggS", 4)) return ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
    if (n >= 4 && !memcmp(d, "fLaC", 4)) return ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC;
    if (n >= 4 && !memcmp(d, "RIFF", 4)) return ESP_AUDIO_SIMPLE_DEC_TYPE_WAV;
    if (n >= 8 && !memcmp(d + 4, "ftyp", 4)) return ESP_AUDIO_SIMPLE_DEC_TYPE_M4A;
    if (n >= 189 && d[0] == 0x47 && d[188] == 0x47) return ESP_AUDIO_SIMPLE_DEC_TYPE_TS;
    if (n >= 10 && !memcmp(d, "ID3", 3)) {  // a tag says nothing: look behind it when it is short
        size_t size = 10 + (((d[6] & 0x7F) << 21) | ((d[7] & 0x7F) << 14) | ((d[8] & 0x7F) << 7) | (d[9] & 0x7F));
        return size + 2 <= n ? typeFromData(d + size, n - size) : ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
    }
    if (n >= 2 && d[0] == 0xFF && (d[1] & 0xF6) == 0xF0) return ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;  // ADTS
    if (n >= 2 && d[0] == 0xFF && (d[1] & 0xE0) == 0xE0) return ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
    return ESP_AUDIO_SIMPLE_DEC_TYPE_NONE;
}

// Puts bytes into the input buffer; waits while it is full. False = the session ended.
bool push(const uint8_t* p, size_t n, uint32_t gen) {
    while (n > 0) {
        if (!alive(gen)) return false;
        size_t sent = xStreamBufferSend(sIn, p, n, pdMS_TO_TICKS(100));
        p += sent;
        n -= sent;
    }
    return true;
}

// ---------------------------------------------------------------- reading: plain stream

struct IcyDemux {
    int         metaint = 0, audioLeft = 0, metaNeed = -1;
    std::string meta, lastTitle;

    void reset(int interval) {
        metaint = audioLeft = interval;
        metaNeed = -1;
        meta.clear();
    }

    void parseMeta() {
        size_t a = meta.find("StreamTitle='");
        if (a == std::string::npos) return;
        a += 13;
        size_t b = meta.find("';", a);
        if (b == std::string::npos) b = meta.find('\0', a);
        std::string title = toUtf8(meta.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (title == lastTitle) return;
        lastTitle = title;
        emit(Audio::evt_streamtitle, title.c_str());
    }

    bool feed(const uint8_t* p, int n, uint32_t gen) {
        if (!metaint) return push(p, n, gen);
        while (n > 0) {
            if (audioLeft > 0) {
                int k = std::min(n, audioLeft);
                if (!push(p, k, gen)) return false;
                p += k;
                n -= k;
                audioLeft -= k;
            } else if (metaNeed < 0) {
                metaNeed = *p * 16;
                p++;
                n--;
                meta.clear();
                if (metaNeed == 0) {
                    metaNeed = -1;
                    audioLeft = metaint;
                }
            } else {
                int k = std::min<int>(n, metaNeed - (int)meta.size());
                meta.append((const char*)p, k);
                p += k;
                n -= k;
                if ((int)meta.size() >= metaNeed) {
                    parseMeta();
                    metaNeed = -1;
                    audioLeft = metaint;
                }
            }
        }
        return true;
    }
};

void runStream(uint32_t gen, uint8_t* buf, size_t cap) {
    IcyDemux icy;
    icy.reset(S.conn.metaint);
    bool     finite = S.conn.remaining > 0;  // a file on a web server, not a live stream
    bool     retried = false;
    uint32_t lastData = nowMs();
    while (alive(gen)) {
        int r = S.conn.read(buf, cap);
        if (r > 0) {
            lastData = nowMs();
            retried = false;
            if (!icy.feed(buf, r, gen)) break;
            continue;
        }
        if (r == 0 && nowMs() - lastData < LOST_AFTER_MS) continue;
        if (r < 0 && finite) break;  // the whole file has been read
        // The connection broke or went silent: one new connection, as the library did.
        emit(Audio::evt_info, "Stream lost");
        S.conn.close();
        std::string url = S.url;
        if (retried || !alive(gen) || !openFollow(S.conn, url)) break;
        retried = true;
        sReannounce = true;  // the sketch shows "loading" from "Stream lost" until the next report
        icy.reset(S.conn.metaint);
        lastData = nowMs();
    }
    S.conn.close();
}

void runFile(uint32_t gen, uint8_t* buf, size_t cap) {
    while (alive(gen)) {
        size_t n = fread(buf, 1, cap, S.file);
        if (n == 0) break;
        if (!push(buf, n, gen)) break;
    }
    fclose(S.file);
    S.file = nullptr;
}

// ---------------------------------------------------------------- reading: HLS

struct HlsSegment {
    long        seq;
    std::string url;
    std::string title;  // from #EXTINF, when the station puts it there
};

// The value of key="value" in an #EXTINF line.
std::string extinfValue(const std::string& l, const char* key) {
    std::string k = std::string(key) + "=\"";
    size_t      a = l.find(k);
    if (a == std::string::npos) return "";
    a += k.size();
    size_t b = l.find('"', a);
    std::string v = l.substr(a, b == std::string::npos ? std::string::npos : b - a);
    size_t      x = v.find_first_not_of(' ');
    return x == std::string::npos ? "" : v.substr(x, v.find_last_not_of(' ') - x + 1);
}

// Media playlist: segments with their sequence numbers.
void parseMediaPlaylist(const std::string& text, const std::string& base, std::vector<HlsSegment>& segs,
                        int& targetS, bool& ended) {
    long        seq = 0;
    std::string title;
    segs.clear();
    targetS = 6;
    ended = false;
    forLines(text, [&](const std::string& l) {
        if (l.compare(0, 22, "#EXT-X-MEDIA-SEQUENCE:") == 0) seq = atol(l.c_str() + 22);
        else if (l.compare(0, 22, "#EXT-X-TARGETDURATION:") == 0) targetS = atoi(l.c_str() + 22);
        else if (l.compare(0, 14, "#EXT-X-ENDLIST") == 0) ended = true;
        else if (l.compare(0, 8, "#EXTINF:") == 0) {
            std::string t = extinfValue(l, "title"), a = extinfValue(l, "artist");
            title = a.empty() || t.empty() ? t : a + " - " + t;
        } else if (l[0] != '#') {
            segs.push_back({seq++, resolveUrl(base, l), toUtf8(title)});
            title.clear();
        }
    });
}

// One segment into the input buffer. Packed audio segments start with ID3 tags (a timestamp,
// sometimes the title), which are skipped so that the decoder sees one continuous stream.
enum class Fetch { Ok, NothingSent, Cut };

Fetch fetchSegment(const std::string& segUrl, uint32_t gen, uint8_t* buf, size_t cap) {
    Conn        c;
    std::string url = segUrl;
    if (!openFollow(c, url)) return Fetch::NothingSent;
    bool     known = c.remaining > 0 || c.chunked;  // the server says where the segment ends
    uint8_t  head[10];
    int      headLen = 0;
    long     skip = -1;  // -1 = the first 10 bytes are not known yet
    bool     tagSeen = false, sent = false;
    int      again = 0;  // bytes at the start of buf to look at once more
    uint32_t lastData = nowMs();
    while (alive(gen)) {
        int r = again;
        again = 0;
        if (r == 0) r = c.read(buf, cap);
        if (r < 0) break;
        if (r == 0) {
            if (nowMs() - lastData > LOST_AFTER_MS) return sent ? Fetch::Cut : Fetch::NothingSent;
            continue;
        }
        lastData = nowMs();
        uint8_t* p = buf;
        if (skip < 0) {
            int k = std::min(r, 10 - headLen);
            memcpy(head + headLen, p, k);
            headLen += k;
            p += k;
            r -= k;
            if (headLen < 10) continue;
            if (!memcmp(head, "ID3", 3)) {
                skip = ((head[6] & 0x7F) << 21) | ((head[7] & 0x7F) << 14) | ((head[8] & 0x7F) << 7) | (head[9] & 0x7F);
                tagSeen = true;
            } else {
                skip = 0;
                sent = true;
                if (!push(head, 10, gen)) return Fetch::Ok;
            }
        }
        if (skip > 0) {
            long k = std::min<long>(skip, r);
            p += k;
            r -= k;
            skip -= k;
        }
        if (tagSeen && skip == 0) {
            // iHeart sends two tags, a timestamp and the title: look for another one.
            tagSeen = false;
            skip = -1;
            headLen = 0;
            if (r > 0) {
                memmove(buf, p, r);
                again = r;
            }
            continue;
        }
        if (r > 0) {
            sent = true;
            if (!push(p, r, gen)) return Fetch::Ok;
        }
    }
    if (skip < 0 && headLen > 0) {  // a segment shorter than 10 bytes
        sent = true;
        push(head, headLen, gen);
    }
    if (!alive(gen)) return Fetch::Ok;
    // The connection closed before the announced end: the rest of this segment is missing.
    if (known && !c.complete) return sent ? Fetch::Cut : Fetch::NothingSent;
    return Fetch::Ok;
}

void runHls(uint32_t gen, uint8_t* buf, size_t cap) {
    std::vector<HlsSegment> segs;
    std::string             text;
    long                    lastSeq = -1;
    bool                    started = false;
    int                     failures = 0, segFailures = 0;
    std::string             lastTitle;
    uint32_t                lastNew = nowMs();
    while (alive(gen)) {
        int  targetS = 6;
        bool ended = false, ok = false;
        {
            Conn        c;
            std::string url = S.url;
            ok = openFollow(c, url) && readAll(c, text, PLAYLIST_MAX, CONNECT_TIMEOUT_MS);
        }
        if (!ok) {
            if (++failures >= 4) {
                emit(Audio::evt_info, "Stream lost");
                return;
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        failures = 0;
        parseMediaPlaylist(text, S.url, segs, targetS, ended);
        if (segs.empty()) {
            emit(Audio::evt_info, "Stream lost");
            return;
        }
        if (!started) {
            // A live playlist: start three segments before its end, like other players do.
            lastSeq = ended ? segs.front().seq - 1 : std::max(segs.front().seq, segs.back().seq - 2) - 1;
            started = true;
        }
        if (lastSeq < segs.front().seq - 1) lastSeq = segs.front().seq - 1;  // fell behind the playlist
        bool got = false;
        for (const HlsSegment& s : segs) {
            if (s.seq <= lastSeq) continue;
            if (!alive(gen)) return;
            if (!s.title.empty() && s.title != lastTitle) {
                lastTitle = s.title;
                emit(Audio::evt_streamtitle, lastTitle.c_str());
            }
            // A second try only when nothing of the segment went to the decoder; a segment cut
            // in the middle is left as it is, because fetching it again would play its start twice.
            Fetch f = fetchSegment(s.url, gen, buf, cap);
            if (f == Fetch::NothingSent && alive(gen)) f = fetchSegment(s.url, gen, buf, cap);
            if (f != Fetch::NothingSent) {
                segFailures = 0;
            } else if (++segFailures >= 6) {  // six segments in a row with nothing: nothing there
                emit(Audio::evt_info, "Stream lost");
                return;
            }
            lastSeq = s.seq;
            got = true;
            lastNew = nowMs();
        }
        if (ended) return;
        if (!got) {
            if (nowMs() - lastNew > 5 * LOST_AFTER_MS) {
                emit(Audio::evt_info, "Stream lost");
                return;
            }
            for (int i = 0; i < targetS * 5 && alive(gen); i++) vTaskDelay(pdMS_TO_TICKS(100));  // half a segment
        }
    }
}

void netTask(void*) {
    const size_t cap = 4096;
    uint8_t*     buf = (uint8_t*)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
    for (;;) {
        xSemaphoreTake(sNetStart, portMAX_DELAY);
        uint32_t gen = sGen.load();
        if (alive(gen)) {
            if (S.kind == Kind::Stream) runStream(gen, buf, cap);
            else if (S.kind == Kind::Hls) runHls(gen, buf, cap);
            else if (S.kind == Kind::File) runFile(gen, buf, cap);
            sNetEos = true;
        }
        sNetBusy = false;
    }
}

// ---------------------------------------------------------------- output: level, spectrum, I2S

// Rise at most `attack`, hold, then fall at most `release` per step.
void follow(uint32_t& shown, uint32_t measured, uint32_t attack, uint32_t release, uint8_t hold, uint8_t& holdLeft) {
    if (measured > shown) {
        holdLeft = hold;
        shown = std::min(shown + attack, measured);
    } else if (holdLeft) {
        holdLeft--;
    } else {
        shown -= std::min(shown - measured, release);
    }
}

// Level meter and spectrum with the scales of the library, which the LED modes are tuned to.
struct Meters {
    static constexpr int FFT_SIZE = 512, BANDS = 15, STEP = OUT_RATE / 20;  // one result per 50 ms

    // level
    uint64_t sumL = 0, sumR = 0;
    uint32_t maxL = 0, maxR = 0, count = 0;
    uint32_t bar[2] = {0, 0}, peak[2] = {0, 0};
    uint8_t  barHold[2] = {0, 0}, peakHold[2] = {0, 0};
    uint8_t  curve[256];
    // spectrum
    int16_t* samples = nullptr;
    float *  window = nullptr, *fft = nullptr;
    int      fill = 0, sinceOut = 0;
    uint32_t band[BANDS] = {}, bandPeak[BANDS] = {};
    uint8_t  bandHold[BANDS] = {}, bandPeakHold[BANDS] = {};
    bool     fftReady = false;

    void init() {
        for (int i = 0; i < 256; i++) curve[i] = (uint8_t)lround(255.0 * sqrt(i / 255.0));
    }

    void emitLevel() {
        emitVec(Audio::evt_vu, {curve[std::min<uint32_t>(bar[0], 255)], curve[std::min<uint32_t>(bar[1], 255)],
                                curve[std::min<uint32_t>(peak[0], 255)], curve[std::min<uint32_t>(peak[1], 255)]});
    }

    void level(const int32_t* b, int frames) {
        for (int i = 0; i < frames; i++) {
            uint32_t l = std::min<uint32_t>((uint32_t)llabs((long long)b[2 * i]) >> 23, 255);
            uint32_t r = std::min<uint32_t>((uint32_t)llabs((long long)b[2 * i + 1]) >> 23, 255);
            sumL += l;
            sumR += r;
            maxL = std::max(maxL, l);
            maxR = std::max(maxR, r);
            if (++count < (uint32_t)STEP) continue;
            follow(bar[0], sumL / count, 200, 30, 1, barHold[0]);
            follow(bar[1], sumR / count, 200, 30, 1, barHold[1]);
            follow(peak[0], maxL, 200, 10, 2, peakHold[0]);
            follow(peak[1], maxR, 200, 10, 2, peakHold[1]);
            emitLevel();
            sumL = sumR = maxL = maxR = count = 0;
        }
    }

    void emitSpectrum() {
        emitVec(Audio::evt_spectrum, std::vector<uint32_t>(band, band + BANDS), std::vector<uint32_t>(bandPeak, bandPeak + BANDS));
    }

    void spectrum(const int32_t* b, int frames) {
        struct Band {
            uint16_t first, last;
            float    weight;
        };
        static const Band bands[BANDS] = {{1, 1, 0.10f / 1},     {3, 3, 0.2f / 1},      {5, 7, 0.30f / 3},     {8, 11, 0.40f / 4},
                                          {12, 16, 0.50f / 5},   {17, 23, 0.70f / 7},   {24, 32, 1.0f / 9},    {33, 44, 1.0f / 12},
                                          {45, 60, 1.0f / 16},   {61, 80, 1.0f / 20},   {81, 104, 1.1f / 24},  {105, 132, 1.2f / 28},
                                          {133, 164, 1.3f / 32}, {165, 200, 1.4f / 36}, {201, 228, 1.5f / 28}};
        if (!fftReady) {
            samples = (int16_t*)heap_caps_calloc(FFT_SIZE, sizeof(int16_t), MALLOC_CAP_SPIRAM);
            window = (float*)heap_caps_malloc(FFT_SIZE * sizeof(float), MALLOC_CAP_SPIRAM);
            fft = (float*)heap_caps_aligned_alloc(16, FFT_SIZE * 2 * sizeof(float), MALLOC_CAP_DEFAULT);
            if (!samples || !window || !fft || dsps_fft2r_init_fc32(nullptr, FFT_SIZE) != ESP_OK) return;
            for (int i = 0; i < FFT_SIZE; i++) window[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / (FFT_SIZE - 1)));
            fftReady = true;
        }
        for (int i = 0; i < frames; i++) {
            samples[fill++] = (int16_t)((b[2 * i] >> 17) + (b[2 * i + 1] >> 17));
            if (fill < FFT_SIZE) continue;
            for (int k = 0; k < FFT_SIZE; k++) {
                fft[2 * k] = samples[k] * window[k];
                fft[2 * k + 1] = 0;
            }
            memmove(samples, samples + FFT_SIZE / 2, FFT_SIZE / 2 * sizeof(int16_t));
            fill = FFT_SIZE / 2;
            sinceOut += FFT_SIZE / 2;
            if (sinceOut < STEP) continue;
            sinceOut -= STEP;
            dsps_fft2r_fc32(fft, FFT_SIZE);
            dsps_bit_rev_fc32(fft, FFT_SIZE);
            for (int bnd = 0; bnd < BANDS; bnd++) {
                float power = 0;
                for (int k = bands[bnd].first; k <= bands[bnd].last; k++) power += fft[2 * k] * fft[2 * k] + fft[2 * k + 1] * fft[2 * k + 1];
                float db = std::clamp(10.0f * log10f(power * bands[bnd].weight + 1.0f), 90.0f, 120.0f);
                uint32_t measured = (uint32_t)((db - 90.0f) / 30.0f * 255.0f + 0.5f);
                follow(band[bnd], measured, 100, 20, 1, bandHold[bnd]);
                follow(bandPeak[bnd], measured, 200, 10, 2, bandPeakHold[bnd]);
            }
            emitSpectrum();
        }
    }

    // Nothing plays any more: the displays fall back to zero.
    void silence() {
        memset(bar, 0, sizeof(bar));
        memset(peak, 0, sizeof(peak));
        memset(band, 0, sizeof(band));
        memset(bandPeak, 0, sizeof(bandPeak));
        sumL = sumR = maxL = maxR = count = 0;
        fill = sinceOut = 0;
        if (sSelf->settings.VU_LEVEL) emitLevel();
        if (sSelf->settings.SPECTRUM) emitSpectrum();
    }
};
Meters sMeters;

struct Output {
    esp_ae_rate_cvt_handle_t cvt = nullptr;
    uint32_t                 cvtRate = 0;
    esp_ae_eq_handle_t       eq = nullptr;
    int16_t *                stereo = nullptr, *resampled = nullptr;
    uint32_t                 stereoCap = 0, resampledCap = 0;
    int32_t                  block[BLOCK_FRAMES * 2];
    uint64_t                 framesWritten = 0;
    int64_t                  firstWriteUs = 0;

    void applyTone() {
        sToneDirty = false;
        if (eq) esp_ae_eq_close(eq);
        eq = nullptr;
        int low = sTone[0], mid = sTone[1], high = sTone[2];
        if (!low && !mid && !high) return;
        // The bands of the library: shelves at 500 Hz and 6 kHz, a peak at 1.8 kHz.
        esp_ae_eq_filter_para_t para[3] = {{ESP_AE_EQ_FILTER_LOW_SHELF, 500, 0.7f, (float)low},
                                           {ESP_AE_EQ_FILTER_PEAK, 1800, 0.7f, (float)mid},
                                           {ESP_AE_EQ_FILTER_HIGH_SHELF, 6000, 0.7f, (float)high}};
        esp_ae_eq_cfg_t cfg = {OUT_RATE, 2, 16, 3, para};
        if (esp_ae_eq_open(&cfg, &eq) != ESP_AE_ERR_OK) {
            eq = nullptr;
            return;
        }
        for (int i = 0; i < 3; i++) esp_ae_eq_enable_filter(eq, i);
    }

    // Decoded 16-bit PCM of any rate, mono or stereo, to the speaker. False = stop decoding.
    bool write(int16_t* pcm, uint32_t frames, int channels, uint32_t rate, uint32_t gen) {
        if (channels != 2) {  // mono (or more than two: the first two are kept)
            if (frames > stereoCap) {
                stereoCap = frames;
                stereo = (int16_t*)heap_caps_realloc(stereo, stereoCap * 4, MALLOC_CAP_SPIRAM);
            }
            if (!stereo) return false;
            for (uint32_t i = 0; i < frames; i++) {
                stereo[2 * i] = pcm[i * channels];
                stereo[2 * i + 1] = channels == 1 ? pcm[i] : pcm[i * channels + 1];
            }
            pcm = stereo;
        }
        if (rate == OUT_RATE * 2 || rate == OUT_RATE * 4) {
            // 96 and 192 kHz FLAC: the average of 2 or 4 frames, in place. The resampler would
            // take more processor time than there is at these rates.
            int k = rate / OUT_RATE;
            frames /= k;
            for (uint32_t i = 0; i < frames; i++) {
                int32_t l = 0, r = 0;
                for (int j = 0; j < k; j++) {
                    l += pcm[(i * k + j) * 2];
                    r += pcm[(i * k + j) * 2 + 1];
                }
                pcm[2 * i] = (int16_t)(l / k);
                pcm[2 * i + 1] = (int16_t)(r / k);
            }
            rate = OUT_RATE;
        }
        if (rate != OUT_RATE) {
            if (!cvt || cvtRate != rate) {
                if (cvt) esp_ae_rate_cvt_close(cvt);
                cvt = nullptr;
                esp_ae_rate_cvt_cfg_t cfg = {rate, OUT_RATE, 2, 16, 2, ESP_AE_RATE_CVT_PERF_TYPE_SPEED};
                if (esp_ae_rate_cvt_open(&cfg, &cvt) != ESP_AE_ERR_OK) {
                    cvt = nullptr;
                    emitf(Audio::evt_info, "unsupported sample rate %u", (unsigned)rate);
                    return false;
                }
                cvtRate = rate;
            }
            uint32_t need = 0;
            esp_ae_rate_cvt_get_max_out_sample_num(cvt, frames, &need);
            if (need > resampledCap) {
                resampledCap = need;
                resampled = (int16_t*)heap_caps_realloc(resampled, resampledCap * 4, MALLOC_CAP_SPIRAM);
            }
            if (!resampled) return false;
            uint32_t got = resampledCap;
            if (esp_ae_rate_cvt_process(cvt, pcm, frames, resampled, &got) != ESP_AE_ERR_OK) return true;
            pcm = resampled;
            frames = got;
        }
        if (sToneDirty) applyTone();
        if (eq) esp_ae_eq_process(eq, frames, pcm, pcm);
        for (uint32_t done = 0; done < frames;) {
            if (!alive(gen)) return false;
            uint32_t n = std::min<uint32_t>(BLOCK_FRAMES, frames - done);
            float    gain = sGain.load() * 65536.0f;
            for (uint32_t i = 0; i < n * 2; i++) {
                float v = pcm[done * 2 + i] * gain;
                block[i] = v > 2147483520.0f ? INT32_MAX : v < -2147483648.0f ? INT32_MIN : (int32_t)v;
            }
            bool keep = true;
            audio_process_i2s(block, (int16_t)(n * 2), &keep);
            if (sSelf->settings.VU_LEVEL) sMeters.level(block, n);
            if (sSelf->settings.SPECTRUM) sMeters.spectrum(block, n);
            size_t written = 0;
            i2s_channel_write(sTx, block, n * 8, &written, pdMS_TO_TICKS(1000));
            done += n;
            if (!framesWritten) firstWriteUs = esp_timer_get_time();
            framesWritten += n;
        }
        return true;
    }

    // How far the sound written so far lags behind the clock, in ms: it grows by the length of
    // every hole in the sound (the speaker played silence because nothing was ready).
    int32_t lagMs() {
        if (!framesWritten) return 0;
        return (int32_t)((esp_timer_get_time() - firstWriteUs) / 1000 - (int64_t)(framesWritten * 1000 / OUT_RATE));
    }

    void end() {
        framesWritten = 0;
        if (cvt) esp_ae_rate_cvt_close(cvt);
        cvt = nullptr;
        cvtRate = 0;
    }
};
Output sOut;

// ---------------------------------------------------------------- decoding

const char* codecName(int type, const uint8_t* d, size_t n) {
    switch (type) {
        case ESP_AUDIO_SIMPLE_DEC_TYPE_MP3: return "MP3";
        case ESP_AUDIO_SIMPLE_DEC_TYPE_AAC:
        case ESP_AUDIO_SIMPLE_DEC_TYPE_TS: return "AAC";
        case ESP_AUDIO_SIMPLE_DEC_TYPE_M4A: return "M4A";
        case ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC: return "FLAC";
        case ESP_AUDIO_SIMPLE_DEC_TYPE_WAV: return "WAV";
        case ESP_AUDIO_SIMPLE_DEC_TYPE_OGG:
            for (size_t i = 0; i + 8 <= n; i++) {
                if (!memcmp(d + i, "OpusHead", 8)) return "OPUS";
                if (!memcmp(d + i, "\x01vorbis", 7)) return "VORBIS";
                if (!memcmp(d + i, "\x7f" "FLAC", 5)) return "FLAC";
            }
            return "OGG";
        default: return "unknown";
    }
}

// Decodes the session's input until it ends. True = it ended by itself (end of file or stream).
bool runDecode(uint32_t gen) {
    const uint32_t inCap = 8192;
    uint8_t*       in = (uint8_t*)heap_caps_malloc(inCap, MALLOC_CAP_SPIRAM);
    uint32_t       outCap = 16 * 1024;
    uint8_t*       out = (uint8_t*)heap_caps_malloc(outCap, MALLOC_CAP_SPIRAM);
    esp_audio_simple_dec_handle_t dec = nullptr;
    bool           network = S.kind != Kind::File;
    bool           finished = false, announced = false;
    uint32_t       have = 0;

    // Enough first bytes to recognise the format (a TS packet is 188 bytes).
    uint32_t start = nowMs();
    while (alive(gen) && have < 512) {
        have += xStreamBufferReceive(sIn, in + have, 512 - have, pdMS_TO_TICKS(100));
        if (sNetEos && xStreamBufferIsEmpty(sIn)) break;
    }
    int type = typeFromData(in, have);
    if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_NONE) type = S.typeHint;
    if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_NONE) type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
    if (alive(gen) && have > 0) {
        // Many stations send HE-AAC; each container has its own way of asking for it.
        esp_aac_dec_cfg_t aac = ESP_AAC_DEC_CONFIG_DEFAULT();
        aac.aac_plus_enable = true;
        esp_ts_dec_cfg_t  ts = {};
        ts.aac_plus_enable = true;
        esp_m4a_dec_cfg_t m4a = {};
        m4a.aac_plus_enable = true;
        esp_audio_simple_dec_cfg_t cfg = {};
        cfg.dec_type = (esp_audio_simple_dec_type_t)type;
        if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_AAC) {
            cfg.dec_cfg = &aac;
            cfg.cfg_size = sizeof(aac);
        } else if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_TS) {
            cfg.dec_cfg = &ts;
            cfg.cfg_size = sizeof(ts);
        } else if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_M4A) {
            cfg.dec_cfg = &m4a;
            cfg.cfg_size = sizeof(m4a);
        }
        esp_audio_err_t opened = esp_audio_simple_dec_open(&cfg, &dec);
        if (opened != ESP_AUDIO_ERR_OK) {
            dec = nullptr;
            cfg.dec_cfg = nullptr;
            cfg.cfg_size = 0;
            if (esp_audio_simple_dec_open(&cfg, &dec) != ESP_AUDIO_ERR_OK) dec = nullptr;
        }
        if (!dec) emit(Audio::evt_info, "unsupported format");
    }
    bool lossless = false;
    if (dec) {
        sCodec = codecName(type, in, have);
        emit(Audio::evt_info, "stream ready");
        // A reserve before the first sound, so that a slow start does not stutter: about 1.5 s of
        // the stream when the station says its bitrate (16 KB of 1.5 Mb/s FLAC is 85 ms).
        // Lossless streams are always fast and stations often state their bitrate wrongly.
        lossless = !strcmp(sCodec.load(), "FLAC") || !strcmp(sCodec.load(), "WAV");
        size_t prebuffer = lossless ? 300 * 1024 : std::clamp<size_t>((size_t)S.conn.icyBr * 1000 / 8 * 3 / 2, PREBUFFER, 300 * 1024);
        while (network && alive(gen) && !sNetEos && xStreamBufferBytesAvailable(sIn) < prebuffer && nowMs() - start < PREBUFFER_MS)
            vTaskDelay(pdMS_TO_TICKS(20));
    }

    uint32_t errors = 0, carry = 0;
    int32_t  reportedLagMs = 0;
    uint32_t lastSlowMs = 0;  // at most one report in 2 s, like the library
    uint64_t bytesIn = 0, framesOut = 0;
    bool     eos = false;
    while (dec && alive(gen) && !finished) {
        uint32_t n = have;
        have = 0;
        if (n == 0) {
            n = xStreamBufferReceive(sIn, in + carry, std::min<uint32_t>(4096, inCap - carry), pdMS_TO_TICKS(100));
            if (n == 0) {
                if (sNetEos && xStreamBufferIsEmpty(sIn)) {
                    eos = true;
                } else {
                    if (sOut.lagMs() - reportedLagMs >= SLOW_HOLE_MS && nowMs() - lastSlowMs >= 2000) {
                        lastSlowMs = nowMs();
                        sGapMs += sOut.lagMs() - reportedLagMs;
                        sGaps++;
                        reportedLagMs = sOut.lagMs();
                        emit(Audio::evt_info, "slow stream");
                    }
                    // The buffer ran dry: collect about 3 s of the stream (at the rate measured so
                    // far) before going on, instead of playing every trickle with a hole after it.
                    if (network && framesOut > OUT_RATE) {
                        size_t   want = std::clamp<size_t>((size_t)(bytesIn * OUT_RATE / framesOut) * 3, PREBUFFER, 400 * 1024);
                        uint32_t since = nowMs();
                        while (alive(gen) && !sNetEos && xStreamBufferBytesAvailable(sIn) < want && nowMs() - since < REBUFFER_MS)
                            vTaskDelay(pdMS_TO_TICKS(20));
                    }
                    continue;
                }
            }
        }
        bytesIn += n;
        n += carry;
        carry = 0;
        esp_audio_simple_dec_raw_t raw = {};
        raw.buffer = in;
        raw.len = n;
        raw.eos = eos;
        uint32_t idle = 0;  // calls in a row that neither took input nor gave output
        while ((raw.len > 0 || eos) && alive(gen)) {
            esp_audio_simple_dec_out_t frame = {};
            frame.buffer = out;
            frame.len = outCap;
            esp_audio_err_t r = esp_audio_simple_dec_process(dec, &raw, &frame);
            if (r == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH && frame.needed_size > outCap) {
                outCap = frame.needed_size;
                out = (uint8_t*)heap_caps_realloc(out, outCap, MALLOC_CAP_SPIRAM);
                if (!out) {
                    finished = true;
                    break;
                }
                continue;
            }
            if (r != ESP_AUDIO_ERR_OK && r != ESP_AUDIO_ERR_DATA_LACK && r != ESP_AUDIO_ERR_CONTINUE) {
                // A damaged piece: leave it out. Many in a row = this is not what it claimed to be.
                if (++errors > 200) {
                    emit(Audio::evt_info, "decoding failed");
                    finished = true;
                    break;
                }
                raw.consumed = raw.len;
            }
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
            if (frame.decoded_size == 0) {
                // The library's contract: keep calling with the same data until it is all taken
                // (a container reader may take nothing in one call and still move on inside).
                // The count only guards against a reader that never moves.
                if (raw.consumed == 0 && ++idle > 32) break;
                if (raw.len == 0 && eos) {
                    finished = true;
                    break;
                }
                continue;
            }
            idle = 0;
            esp_audio_simple_dec_info_t info = {};
            if (esp_audio_simple_dec_get_info(dec, &info) != ESP_AUDIO_ERR_OK || (info.bits_per_sample != 16 && info.bits_per_sample != 24 && info.bits_per_sample != 32) || !info.channel || !info.sample_rate) {
                emit(Audio::evt_info, "unsupported sample format");
                finished = true;
                break;
            }
            errors = 0;
            if (sOut.lagMs() - reportedLagMs >= SLOW_HOLE_MS && nowMs() - lastSlowMs >= 2000) {  // short holes add up too
                lastSlowMs = nowMs();
                sGapMs += sOut.lagMs() - reportedLagMs;
                sGaps++;
                reportedLagMs = sOut.lagMs();
                emit(Audio::evt_info, "slow stream");
            }
            int bytes = info.bits_per_sample / 8;
            uint32_t frames = frame.decoded_size / bytes / info.channel;
            if (bytes > 2) {  // 24- and 32-bit FLAC: the top 16 bits, in place
                int16_t* to = (int16_t*)out;
                for (uint32_t i = 0, total = frames * info.channel; i < total; i++) memcpy(&to[i], out + i * bytes + bytes - 2, 2);
            }
            if (sReannounce.exchange(false)) announced = false;
            if (!announced || info.sample_rate != sRate || info.channel != sChannels) {
                sRate = info.sample_rate;
                sChannels = info.channel;
                sBits = info.bits_per_sample;
                if (!announced) {
                    // The decoder's own figure is only trusted when it looks like bits per second.
                    uint32_t bitrate = S.conn.icyBr > 0 && !lossless ? S.conn.icyBr * 1000 : info.bitrate >= 8000 ? info.bitrate : 0;
                    sBitrate = bitrate;
                    emitf(Audio::evt_info, "Channels: %u", (unsigned)info.channel);
                    emitf(Audio::evt_info, "SampleRate (Hz): %u", (unsigned)info.sample_rate);
                    if (bitrate) emitf(Audio::evt_bitrate, "%u", (unsigned)bitrate);
                }
                announced = true;
            }
            framesOut += (uint64_t)frames * OUT_RATE / info.sample_rate;
            if (!sBitrate && framesOut > 3 * OUT_RATE) {  // the stream does not say: measured over 3 s
                sBitrate = (uint32_t)(bytesIn * 8 * OUT_RATE / framesOut);
                emitf(Audio::evt_bitrate, "%u", (unsigned)sBitrate.load());
            }
            if (!sOut.write((int16_t*)out, frames, info.channel, info.sample_rate, gen)) {
                finished = !alive(gen) ? false : true;
                break;
            }
        }
        if (eos) finished = true;
        // What the decoder did not take (a TS packet cut in two, for one) goes in front of the
        // next read. It would be lost otherwise, and a TS reader then loses its place.
        carry = !finished && raw.len > 0 && raw.len < inCap / 2 ? raw.len : 0;
        if (carry) memmove(in, raw.buffer, carry);
    }
    bool natural = alive(gen);
    if (dec) esp_audio_simple_dec_close(dec);
    sOut.end();
    free(in);
    free(out);
    return natural;
}

void decTask(void*) {
    for (;;) {
        xSemaphoreTake(sDecStart, portMAX_DELAY);
        uint32_t gen = sGen.load();
        if (alive(gen)) {
            if (runDecode(gen)) {
                // The end came by itself: the session is over, and the reader stops too.
                std::string name = S.name;
                sRun = false;
                emit(Audio::evt_eof, name.c_str());
            }
            sMeters.silence();
        }
        sDecBusy = false;
    }
}

void startSession() {
    sNetEos = false;
    sReannounce = false;
    sCodec = "unknown";
    sBitrate = sRate = 0;
    sChannels = sBits = 0;
    sNetBusy = sDecBusy = true;
    sRun = true;
    xSemaphoreGive(sNetStart);
    xSemaphoreGive(sDecStart);
}

}  // namespace

// ---------------------------------------------------------------- the class

Audio::Audio() {
    sSelf = this;
    for (auto& t : sTone) t = 0;
}

bool Audio::setPinout(uint8_t BCLK, uint8_t LRC, uint8_t DOUT, int8_t MCLK) {
    if (sTx) return true;
    if (!sEventLock) sEventLock = xSemaphoreCreateMutex();
    if (!sNetStart) sNetStart = xSemaphoreCreateBinary();
    if (!sDecStart) sDecStart = xSemaphoreCreateBinary();
    uint8_t* storage = (uint8_t*)heap_caps_malloc(IN_BUF_SIZE + 1, MALLOC_CAP_SPIRAM);
    static StaticStreamBuffer_t inCtl;
    if (!storage || !sEventLock) {
        free(storage);
        return false;
    }
    if (!sIn) sIn = xStreamBufferCreateStatic(IN_BUF_SIZE + 1, 1, storage, &inCtl);
    else free(storage);  // a second call after a failed one: the buffer is already there

    esp_audio_dec_register_default();
    esp_audio_simple_dec_register_default();
    sMeters.init();

    // Same I2S format as the library: 48 kHz, 32-bit stereo, MCLK = 256 fs. The sketch's
    // microphones read on these clocks, so the channel stays enabled and sends silence when idle.
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = 16;
    chan.dma_frame_num = BLOCK_FRAMES;
    chan.auto_clear = true;
    if (i2s_new_channel(&chan, &sTx, nullptr) != ESP_OK) {
        sTx = nullptr;
        return false;
    }
    i2s_std_config_t out = {};
    out.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(OUT_RATE);
    out.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    out.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    out.gpio_cfg.mclk = MCLK < 0 ? I2S_GPIO_UNUSED : (gpio_num_t)MCLK;
    out.gpio_cfg.bclk = (gpio_num_t)BCLK;
    out.gpio_cfg.ws = (gpio_num_t)LRC;
    out.gpio_cfg.dout = (gpio_num_t)DOUT;
    out.gpio_cfg.din = I2S_GPIO_UNUSED;
    if (i2s_channel_init_std_mode(sTx, &out) != ESP_OK || i2s_channel_enable(sTx) != ESP_OK) {
        i2s_del_channel(sTx);
        sTx = nullptr;
        return false;
    }

    // The reader sits on core 0 with the network stack (TLS is its main load); there the
    // decoder starved it on fast FLAC. The decoder is on core 1 above the sketch's tasks, so
    // that a busy web server does not make holes in the sound; it sleeps in the I2S write most
    // of the time. Espressif asks for about 20 KB of decoder stack.
    xTaskCreatePinnedToCore(netTask, "audio_net", 12 * 1024, nullptr, 2, &sNetTask, 0);
    xTaskCreatePinnedToCore(decTask, "audio_dec", 24 * 1024, nullptr, 2, &sDecTask, 1);
    return sNetTask && sDecTask;
}

void Audio::setOutputSampleRate(OutputSR_t) {}

uint32_t Audio::stopSong() {
    sRun = false;
    sGen++;
    while (sNetBusy.load() || sDecBusy.load()) vTaskDelay(pdMS_TO_TICKS(5));
    S.conn.close();
    if (S.file) fclose(S.file);
    S.file = nullptr;
    S.kind = Kind::None;
    if (sIn) xStreamBufferReset(sIn);
    return 0;
}

bool Audio::connecttohost(const char* host, const char*, const char*) {
    if (!sTx || !host) return false;
    stopSong();
    std::string url = host;
    std::string text;
    emitf(evt_info, "connect to: \"%s\"", host);
    // Up to four steps from a playlist to the stream itself (.m3u/.pls, HLS master, media playlist).
    for (int step = 0; step < 4; step++) {
        if (!openFollow(S.conn, url)) {
            S.conn.close();
            emitf(evt_info, "connection to \"%s\" failed", url.c_str());
            return false;
        }
        const char* ct = S.conn.ctype.c_str();
        std::string path = pathOnly(url);
        bool        playlist = strcasestr(ct, "mpegurl") || strcasestr(ct, "scpls") || endsWith(path, ".m3u8") ||
                               endsWith(path, ".m3u") || endsWith(path, ".pls");
        if (!playlist) {
            S.kind = Kind::Stream;
            S.url = S.name = url;
            S.typeHint = typeFromContentType(S.conn.ctype);
            if (S.typeHint == ESP_AUDIO_SIMPLE_DEC_TYPE_NONE) S.typeHint = typeFromName(url);
            emit(evt_lasthost, url.c_str());
            if (!S.conn.icyName.empty()) emit(evt_name, S.conn.icyName.c_str());
            if (!S.conn.icyDesc.empty()) emit(evt_icydescription, S.conn.icyDesc.c_str());
            if (!S.conn.icyGenre.empty()) emit(evt_genre, S.conn.icyGenre.c_str());
            if (!S.conn.icyUrl.empty()) emit(evt_icyurl, S.conn.icyUrl.c_str());
            startSession();
            return true;
        }
        bool got = readAll(S.conn, text, PLAYLIST_MAX, CONNECT_TIMEOUT_MS);
        S.conn.close();
        if (!got) return false;
        std::string next;
        if (text.find("#EXT-X-STREAM-INF") != std::string::npos) {
            // HLS master playlist: the variant with the highest bitrate.
            long best = -1;
            bool take = false;
            forLines(text, [&](const std::string& l) {
                if (l.compare(0, 18, "#EXT-X-STREAM-INF:") == 0) {
                    const char* b = strcasestr(l.c_str(), "BANDWIDTH=");
                    long        bw = b ? atol(b + 10) : 0;
                    take = bw > best;
                    if (take) best = bw;
                } else if (l[0] != '#') {
                    if (take) next = l;
                    take = false;
                }
            });
        } else if (text.find("#EXT-X-MAP") != std::string::npos) {
            emit(evt_info, "unsupported format");  // HLS with fMP4 segments
            return false;
        } else if (text.find("#EXT-X-TARGETDURATION") != std::string::npos || text.find("#EXT-X-MEDIA-SEQUENCE") != std::string::npos) {
            S.kind = Kind::Hls;
            S.url = S.name = url;
            S.typeHint = ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;
            S.conn.icyBr = 0;
            emit(evt_lasthost, url.c_str());
            startSession();
            return true;
        } else {
            // .m3u: the first address; .pls: File1=
            forLines(text, [&](const std::string& l) {
                if (!next.empty()) return;
                if (l.compare(0, 4, "http") == 0) next = l;
                else if (strncasecmp(l.c_str(), "File", 4) == 0 && l.find('=') != std::string::npos) next = l.substr(l.find('=') + 1);
            });
        }
        if (next.empty()) return false;
        url = resolveUrl(url, next);
    }
    return false;
}

bool Audio::connecttoFS(fs::FS&, const char* path, int32_t) {
    if (!sTx || !path) return false;
    stopSong();
    // The sketch's only file system is FFat, which the Arduino core mounts at /ffat.
    std::string full = std::string("/ffat") + (path[0] == '/' ? "" : "/") + path;
    S.file = fopen(full.c_str(), "rb");
    if (!S.file) {
        emitf(evt_info, "file \"%s\" not found", path);
        return false;
    }
    S.kind = Kind::File;
    S.url = S.name = path;
    S.typeHint = typeFromName(path);
    S.conn.icyBr = 0;
    startSession();
    return true;
}

void Audio::setVolume(uint8_t vol, uint8_t) {
    // The library's curve, which the sketch's clap and scare thresholds assume.
    float t = std::min<int>(vol, 21) / 21.0f;
    float db = std::max(-60.0f, -112 * t * t * t + 172 * t * t - 60);
    sGain = vol ? powf(10.0f, db / 20.0f) : 0.0f;
}

void Audio::setTone(float gainLowPass, float gainBandPass, float gainHighPass) {
    sTone[0] = (int)std::clamp(gainLowPass, -12.0f, 12.0f);
    sTone[1] = (int)std::clamp(gainBandPass, -12.0f, 12.0f);
    sTone[2] = (int)std::clamp(gainHighPass, -12.0f, 12.0f);
    sToneDirty = true;
}

void        Audio::loop() {}
bool        Audio::isRunning() { return sRun.load(); }
const char* Audio::getCodecname() { return sCodec.load(); }
uint32_t    Audio::getBitRate() { return sBitrate.load(); }
uint32_t    Audio::getSampleRate() { return sRate.load(); }
uint8_t     Audio::getChannels() { return sChannels.load(); }
uint8_t     Audio::getBitsPerSample() { return sBits.load(); }
uint32_t    Audio::inBufferFilled() { return sIn ? xStreamBufferBytesAvailable(sIn) : 0; }
uint32_t    Audio::inBufferFree() { return IN_BUF_SIZE - inBufferFilled(); }
uint32_t    Audio::outputGaps() { return sGaps.load(); }
uint32_t    Audio::outputGapMs() { return sGapMs.load(); }
