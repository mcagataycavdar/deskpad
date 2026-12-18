#include "pclink.h"

#include "net.h"

namespace pclink {

static const char* DEVICE_ID = "DESKPAD-0.2";

struct LineBuf {
  char buf[256];
  size_t len = 0;
};
static LineBuf usbBuf, netBuf;
static uint32_t lastUsbMs = 0, lastNetMs = 0;
static bool currentFromUsb = true;

void begin() {
  Serial.begin(115200);  // UART0 -> CH343P -> USB-C
  send("HELLO", DEVICE_ID);
}

void send(const char* key, const String& value) {
  String line = String(key) + ":" + value + "\n";
  Serial.print(line);
  net::write(line);
}

void sendUsbOnly(const char* key, const String& value) {
  Serial.print(String(key) + ":" + value + "\n");
}

static bool alive(uint32_t t, uint32_t timeout) { return t != 0 && millis() - t < timeout; }
static bool usbAlive() { return alive(lastUsbMs, 3000); }
static bool netAlive() { return alive(lastNetMs, 6000); }  // Wi-Fi gecikmeleri için daha toleranslı

bool connected() { return usbAlive() || netAlive(); }

Link link() {
  if (usbAlive()) return USB;
  if (netAlive()) return WIFI;
  return NONE;
}

bool lastFromUsb() { return currentFromUsb; }

static void dispatch(const char* raw, bool fromUsb, Handler handler) {
  String line(raw);
  int sep = line.indexOf(':');
  String key = sep < 0 ? line : line.substring(0, sep);
  String value = sep < 0 ? String() : line.substring(sep + 1);
  uint32_t now = millis() | 1;
  if (fromUsb) lastUsbMs = now;
  else lastNetMs = now;
  currentFromUsb = fromUsb;

  if (key == "WHO") {  // PC "kimsin?" diye sorar
    String hello = String("HELLO:") + DEVICE_ID + "\n";
    if (fromUsb) Serial.print(hello);
    else net::write(hello);
    return;
  }
  if (key == "AUTH") {  // sadece Wi-Fi: ajan cihazı doğruluyor
    if (!fromUsb) net::answerAuth(value);
    return;
  }
  if (key == "PING") return;
  handler(key, value);
}

static void feed(LineBuf& b, char c, bool fromUsb, Handler handler) {
  if (c == '\r') return;
  if (c == '\n') {
    b.buf[b.len] = '\0';
    if (b.len > 0) dispatch(b.buf, fromUsb, handler);
    b.len = 0;
  } else if (b.len < sizeof(b.buf) - 1) {
    b.buf[b.len++] = c;
  }
}

void poll(Handler handler) {
  while (Serial.available()) feed(usbBuf, (char)Serial.read(), true, handler);
  int c;
  int budget = 512;
  while (budget-- > 0 && (c = net::read()) >= 0) feed(netBuf, (char)c, false, handler);
}

}  // namespace pclink
