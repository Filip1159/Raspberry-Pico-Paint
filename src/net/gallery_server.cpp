#include "net/gallery_server.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "config.h"
#include "paint/png.h"
#include "paint/pnt.h"
#include "storage/paint_files.h"
#include "storage/pnt_file.h"

namespace paint {
namespace {

constexpr uint32_t kPollIntervalMs = 5;
constexpr int kMaxListed = 64;
constexpr size_t kMaxPathBytes = 32;

WebServer gServer(config::kWebPort);
png::Writer gPng;  // static: the writer carries a 1 KB output buffer

struct Listed {
  char name[kPaintFileNameSize];
  int64_t updated;  // LittleFS last-write time; 0 when the clock wasn't set
};
Listed gListed[kMaxListed];

// Thumbnails are shown at exactly 2x so their pixels stay crisp; the full
// preview is scaled to the window. Width/height attributes give both images
// the canvas aspect ratio before they load.
const char kPageHead[] =
    "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>Pico Paint gallery</title><style>"
    ":root{color-scheme:light dark;--bg:#f4f4f1;--card:#fff;--hdr:#fff;"
    "--text:#1f2328;--dim:#6b7280;--accent:#2563eb;--on-accent:#fff;"
    "--line:#e3e4e8;--tile:#ecebe6}"
    "@media(prefers-color-scheme:dark){:root{--bg:#131416;--card:#1d1f22;"
    "--hdr:#191b1e;--text:#e8e8e6;--dim:#9ca3af;--accent:#60a5fa;"
    "--on-accent:#0b1220;--line:#2e3135;--tile:#26292d}}"
    "*{box-sizing:border-box}"
    "body{margin:0;background:var(--bg);color:var(--text);"
    "font:15px/1.45 system-ui,-apple-system,'Segoe UI',sans-serif}"
    ".top{background:var(--hdr);border-bottom:1px solid var(--line)}"
    ".wrap{max-width:980px;margin:auto;padding:0 16px}"
    ".top .wrap{display:flex;align-items:center;gap:12px;padding-top:14px;padding-bottom:14px}"
    ".logo{flex:none;width:38px;height:38px;border-radius:10px;display:grid;place-items:center;"
    "color:#fff;background:linear-gradient(135deg,#f97316,#ec4899 55%,#6366f1)}"
    "h1{margin:0;font-size:20px;line-height:1.2}"
    ".top p{margin:2px 0 0;color:var(--dim);font-size:13px}"
    ".count{margin:20px 0 12px;color:var(--dim);font-size:14px}"
    "main{display:grid;grid-template-columns:repeat(auto-fill,minmax(176px,1fr));"
    "gap:16px;padding-bottom:40px}"
    "figure{margin:0;background:var(--card);border:1px solid var(--line);border-radius:12px;"
    "padding:12px;display:flex;flex-direction:column;gap:10px;"
    "box-shadow:0 1px 2px rgb(0 0 0/.05)}"
    ".th{display:grid;place-items:center;padding:10px;border-radius:8px;"
    "background:var(--tile);cursor:zoom-in}"
    ".th img{display:block;width:128px;height:172px;background:#fff;"
    "image-rendering:pixelated;box-shadow:0 1px 3px rgb(0 0 0/.18);transition:transform .15s}"
    ".th:hover img{transform:scale(1.04)}"
    "figcaption{display:flex;flex-direction:column;gap:1px;min-height:40px}"
    "figcaption b{font-size:15px}"
    "time{color:var(--dim);font-size:12.5px}"
    ".dl{display:flex;gap:8px;margin-top:auto}"
    ".btn{flex:1;display:inline-flex;align-items:center;justify-content:center;gap:6px;"
    "padding:8px 10px;border-radius:8px;border:1px solid var(--accent);"
    "font:600 13.5px/1 system-ui,sans-serif;text-decoration:none;white-space:nowrap}"
    ".btn::before{content:'';width:14px;height:14px;background:currentColor;"
    "-webkit-mask:var(--dli) center/contain no-repeat;mask:var(--dli) center/contain no-repeat}"
    ":root{--dli:url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' "
    "viewBox='0 0 16 16'%3E%3Cpath d='M8 2v8M4.5 7 8 10.5 11.5 7M3 13.5h10' fill='none' "
    "stroke='%23000' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'/%3E"
    "%3C/svg%3E\")}"
    ".btn.p{background:var(--accent);color:var(--on-accent)}"
    ".btn.s{background:none;color:var(--accent)}"
    ".btn.p:hover{filter:brightness(1.1)}"
    ".btn.s:hover{background:color-mix(in srgb,var(--accent) 12%,transparent)}"
    ".btn:focus-visible,.th:focus-visible,.x:focus-visible{outline:2px solid var(--accent);"
    "outline-offset:2px}"
    ".empty{grid-column:1/-1;color:var(--dim);text-align:center;padding:56px 0}"
    "dialog{padding:0;border:0;border-radius:14px;background:var(--card);color:var(--text);"
    "max-width:calc(100vw - 24px);max-height:calc(100dvh - 24px);overflow:auto;"
    "box-shadow:0 20px 50px rgb(0 0 0/.35)}"
    "dialog::backdrop{background:rgb(0 0 0/.72)}"
    ".vh{display:flex;align-items:center;gap:12px;padding:12px 12px 12px 16px;"
    "border-bottom:1px solid var(--line)}"
    ".vh div{flex:1;min-width:0;display:flex;flex-direction:column}"
    ".x{border:0;background:none;color:var(--dim);font-size:26px;line-height:1;"
    "width:36px;height:36px;border-radius:8px;cursor:pointer}"
    ".x:hover{background:var(--tile);color:var(--text)}"
    ".vb{position:relative;display:grid;place-items:center;padding:12px;background:var(--tile)}"
    ".vb img{display:block;background:#fff;image-rendering:pixelated;height:auto;"
    "width:min(640px,calc(100vw - 48px),calc((100dvh - 190px) * 320 / 432))}"
    ".vb.ld img,.vb.er img{visibility:hidden}"
    ".vb.ld::after,.vb.er::after{position:absolute;color:var(--dim);font-size:14px}"
    ".vb.ld::after{content:'Converting to PNG\\2026'}"
    ".vb.er::after{content:'Could not load this drawing.'}"
    ".vf{display:flex;gap:8px;padding:12px}"
    "</style></head><body>";

// Shared by every card and filled in by the script from the clicked card.
const char kPageTail[] =
    "</main></div>"
    "<dialog id=\"v\" aria-label=\"Drawing preview\">"
    "<div class=\"vh\"><div><b></b><time></time></div>"
    "<button class=\"x\" type=\"button\" aria-label=\"Close\">&times;</button></div>"
    "<div class=\"vb\"><img alt=\"\" width=\"320\" height=\"432\"></div>"
    "<div class=\"vf\"><a class=\"btn p\">Download PNG</a><a class=\"btn s\">Download .pnt</a>"
    "</div></dialog>"
    "<script>"
    "const d=document.getElementById('v'),im=d.querySelector('img'),vb=d.querySelector('.vb'),"
    "nm=d.querySelector('b'),tm=d.querySelector('.vh time'),bp=d.querySelector('.vf .p'),"
    "bs=d.querySelector('.vf .s');"
    "const fmt=s=>'Updated '+new Date(s).toLocaleString(undefined,"
    "{dateStyle:'medium',timeStyle:'short'});"
    "document.querySelectorAll('figure time').forEach(t=>t.textContent=fmt(t.dateTime));"
    "im.onload=()=>vb.className='vb';im.onerror=()=>{if(im.getAttribute('src'))vb.className='vb er'};"
    "document.addEventListener('click',e=>{"
    "const a=e.target.closest('.th');"
    "if(!a||!d.showModal||e.button||e.ctrlKey||e.metaKey||e.shiftKey)return;"
    "e.preventDefault();"
    "const f=a.closest('figure'),n=f.dataset.f,s=n.replace(/\\.pnt$/,''),"
    "t=f.querySelector('time');"
    "nm.textContent=s;tm.hidden=!t;tm.textContent=t?t.textContent:'';"
    "bp.href='/png?f='+n;bp.download=s+'.png';bs.href='/pnt?f='+n;bs.download=n;"
    "vb.className='vb ld';im.alt=s;im.src='/png?f='+n;d.showModal()});"
    "d.querySelector('.x').onclick=()=>d.close();"
    "d.addEventListener('click',e=>{if(e.target===d)d.close()});"
    "d.addEventListener('close',()=>im.removeAttribute('src'));"
    "</script></body></html>";

// Names go into HTML and URLs as they are, so only [A-Za-z0-9._-] is allowed.
// The device itself only ever writes imgNNNN.pnt.
bool isServableName(const char* name) {
  if (!name || !isPntFileName(name) || isAutosaveFileName(name)) {
    return false;
  }
  const size_t length = std::strlen(name);
  if (length == 0 || length >= kPaintFileNameSize) {
    return false;
  }
  for (size_t i = 0; i < length; ++i) {
    const char c = name[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    if (!ok) {
      return false;
    }
  }
  return true;
}

// "img0001.pnt" -> "img0001"
void stemOf(const char* name, char* out, size_t capacity) {
  std::snprintf(out, capacity, "%s", name);
  char* dot = std::strrchr(out, '.');
  if (dot) {
    *dot = '\0';
  }
}

// Resolves ?f=<name> to /paint/<name>, or answers 404.
bool requestedDrawing(char* name, char* path) {
  const String arg = gServer.arg("f");
  if (arg.length() < kPaintFileNameSize) {
    std::snprintf(name, kPaintFileNameSize, "%s", arg.c_str());
    if (isServableName(name) && paintFilePath(name, path, kMaxPathBytes) &&
        LittleFS.exists(path)) {
      return true;
    }
  }
  gServer.send(404, "text/plain", "Drawing not found\n");
  return false;
}

bool writeToClient(void* context, const uint8_t* data, size_t length) {
  return static_cast<WiFiClient*>(context)->write(data, length) == length;
}

bool rowToPng(void*, uint16_t, const uint16_t* row) {
  return gPng.writeRow(row);
}

// Keeps the newest kMaxListed drawings (highest imgNNNN), newest first.
int collectDrawings(int& total) {
  int count = 0;
  total = 0;
  File dir = LittleFS.open(kPaintDirectory, "r");
  if (!dir || !dir.isDirectory()) {
    return 0;
  }
  for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    const char* name = entry.name();
    if (entry.isDirectory() || !isServableName(name)) {
      continue;
    }
    ++total;
    int slot = count;
    if (count < kMaxListed) {
      ++count;
    } else {
      slot = 0;
      for (int i = 1; i < count; ++i) {
        if (std::strcmp(gListed[i].name, gListed[slot].name) < 0) {
          slot = i;
        }
      }
      if (std::strcmp(name, gListed[slot].name) <= 0) {
        continue;
      }
    }
    std::snprintf(gListed[slot].name, kPaintFileNameSize, "%s", name);
    const int64_t written = static_cast<int64_t>(entry.getLastWrite());
    gListed[slot].updated = written >= config::kMinValidUnixTime ? written : 0;
  }
  dir.close();

  for (int i = 1; i < count; ++i) {  // insertion sort, newest first
    const Listed key = gListed[i];
    int j = i - 1;
    while (j >= 0 && std::strcmp(gListed[j].name, key.name) < 0) {
      gListed[j + 1] = gListed[j];
      --j;
    }
    gListed[j + 1] = key;
  }
  return count;
}

// <time> in UTC; the page script rewrites it in the viewer's time zone.
void formatUpdated(int64_t updated, char* out, size_t capacity) {
  if (updated == 0) {
    out[0] = '\0';
    return;
  }
  const time_t t = static_cast<time_t>(updated);
  tm utc = {};
  gmtime_r(&t, &utc);
  std::snprintf(out, capacity,
                "<time datetime=\"%04d-%02d-%02dT%02d:%02d:%02dZ\">"
                "Updated %04d-%02d-%02d %02d:%02d UTC</time>",
                utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min,
                utc.tm_sec, utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour,
                utc.tm_min);
}

void handleIndex() {
  int total = 0;
  const int count = collectDrawings(total);

  gServer.sendHeader("Cache-Control", "no-cache");  // must precede the status line
  if (!gServer.chunkedResponseModeStart(200, "text/html; charset=utf-8")) {
    gServer.send(505, "text/plain", "HTTP/1.1 required\n");
    return;
  }
  gServer.sendContent(kPageHead);

  static char buffer[1024];
  std::snprintf(
      buffer, sizeof(buffer),
      "<header class=\"top\"><div class=\"wrap\">"
      "<div class=\"logo\" aria-hidden=\"true\"><svg width=\"20\" height=\"20\" "
      "viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" "
      "stroke-linecap=\"round\" stroke-linejoin=\"round\">"
      "<path d=\"M18.4 2.6a2 2 0 0 1 3 3L11 16l-3-3z\"/>"
      "<path d=\"M7 14a3 3 0 0 0-3 3c0 1.5-1 2.5-2 3 1 .7 2.5 1 4 1a4 4 0 0 0 4-4 3 3 0 0 0-3-3z\"/>"
      "</svg></div><div><h1>Pico Paint</h1><p>Drawing gallery &middot; %s.local</p></div>"
      "</div></header><div class=\"wrap\">",
      config::kOtaHostname);
  gServer.sendContent(buffer);

  if (count < total) {
    std::snprintf(buffer, sizeof(buffer),
                  "<p class=\"count\">Newest %d of %d drawings</p><main>", count, total);
  } else {
    std::snprintf(buffer, sizeof(buffer), "<p class=\"count\">%d drawing%s, newest first</p><main>",
                  count, count == 1 ? "" : "s");
  }
  gServer.sendContent(buffer);

  if (count == 0) {
    gServer.sendContent(
        "<p class=\"empty\">No saved drawings yet. Save one on the device with "
        "Menu &rarr; Save.</p>");
  }
  for (int i = 0; i < count; ++i) {
    const char* name = gListed[i].name;
    char stem[kPaintFileNameSize];
    stemOf(name, stem, sizeof(stem));
    char updated[128];
    formatUpdated(gListed[i].updated, updated, sizeof(updated));
    std::snprintf(buffer, sizeof(buffer),
                  "<figure data-f=\"%s\">"
                  "<a class=\"th\" href=\"/png?f=%s\" title=\"View larger\">"
                  "<img src=\"/thumb?f=%s\" alt=\"%s\" width=\"128\" height=\"172\" "
                  "loading=\"lazy\"></a>"
                  "<figcaption><b>%s</b>%s</figcaption><div class=\"dl\">"
                  "<a class=\"btn p\" href=\"/png?f=%s\" download=\"%s.png\">PNG</a>"
                  "<a class=\"btn s\" href=\"/pnt?f=%s\" download=\"%s\">.pnt</a>"
                  "</div></figure>",
                  name, name, name, stem, stem, updated, name, stem, name, name);
    gServer.sendContent(buffer);
  }
  gServer.sendContent(kPageTail);
  gServer.chunkedResponseFinalize();
}

// Sends a PNG whose rows come from `read`. The size is known up front, so the
// browser gets a Content-Length and a progress bar.
void sendPng(const char* path, const char* downloadName, uint16_t width, uint16_t height,
             bool (*read)(const char*, PntRowFn, void*)) {
  if (downloadName) {
    char disposition[48];
    std::snprintf(disposition, sizeof(disposition), "inline; filename=\"%s\"", downloadName);
    gServer.sendHeader("Content-Disposition", disposition);
  }
  gServer.sendHeader("Cache-Control", "no-cache");
  gServer.setContentLength(png::encodedSize(width, height));
  gServer.send(200, "image/png", "");

  // After the headers nothing can be reported to the browser any more; a
  // failure just ends the connection early and the image shows as broken.
  WiFiClient& client = gServer.client();
  if (!gPng.begin(width, height, writeToClient, &client) || !read(path, rowToPng, nullptr) ||
      !gPng.finish()) {
    Serial.printf("[web] %s: transfer aborted\n", path);
    client.stop();
  }
}

void handlePng() {
  char name[kPaintFileNameSize];
  char path[kMaxPathBytes];
  if (!requestedDrawing(name, path)) {
    return;
  }
  // A full CRC/structure check first: once the headers are out, a damaged
  // file could only produce a truncated image.
  if (!isPntFileValid(path)) {
    gServer.send(500, "text/plain", "This drawing is damaged and can't be converted.\n");
    return;
  }
  char download[kPaintFileNameSize + 4];
  stemOf(name, download, sizeof(download));
  std::strcat(download, ".png");

  const uint32_t started = millis();
  sendPng(path, download, config::kCanvasWidth, config::kCanvasHeight, readPntRows);
  Serial.printf("[web] %s as PNG in %lu ms\n", name,
                static_cast<unsigned long>(millis() - started));
}

void handleThumbnail() {
  char name[kPaintFileNameSize];
  char path[kMaxPathBytes];
  if (requestedDrawing(name, path)) {
    sendPng(path, nullptr, pnt::kThumbnailWidth, pnt::kThumbnailHeight, readPntThumbnailRows);
  }
}

void handlePnt() {
  char name[kPaintFileNameSize];
  char path[kMaxPathBytes];
  if (!requestedDrawing(name, path)) {
    return;
  }
  File file = LittleFS.open(path, "r");
  if (!file) {
    gServer.send(404, "text/plain", "Drawing not found\n");
    return;
  }
  char disposition[48];
  std::snprintf(disposition, sizeof(disposition), "attachment; filename=\"%s\"", name);
  gServer.sendHeader("Content-Disposition", disposition);
  gServer.streamFile(file, "application/octet-stream");
  file.close();
}

void handleNotFound() {
  gServer.send(404, "text/plain", "Not found\n");
}

bool gRoutesRegistered = false;

}  // namespace

void GalleryServer::start() {
  if (running_) {
    return;
  }
  if (!gRoutesRegistered) {
    gServer.on("/", HTTP_GET, handleIndex);
    gServer.on("/png", HTTP_GET, handlePng);
    gServer.on("/thumb", HTTP_GET, handleThumbnail);
    gServer.on("/pnt", HTTP_GET, handlePnt);
    gServer.onNotFound(handleNotFound);
    gRoutesRegistered = true;
  }
  gServer.begin();
  running_ = true;
  const IPAddress ip = WiFi.localIP();
  Serial.printf("[web] gallery at http://%s/\n", ip.toString().c_str());
}

void GalleryServer::stop() {
  if (!running_) {
    return;
  }
  gServer.stop();
  running_ = false;
  Serial.println("[web] gallery stopped");
}

void GalleryServer::handle(uint32_t nowMs) {
  // WebServer allocates a client object on every poll, so don't poll on every
  // 1 ms loop pass; 5 ms adds no noticeable latency.
  if (!running_ || static_cast<int32_t>(nowMs - nextPoll_) < 0) {
    return;
  }
  nextPoll_ = nowMs + kPollIntervalMs;
  gServer.handleClient();
}

}  // namespace paint
