// Un pannello che scarta le raffiche: dopo un po' le luci devono essere tutte giuste
#include "../../src/s/emu/Lights.h"
#include <stdio.h>
#include <stdlib.h>
#include <vector>
struct Panel
{
  std::vector<int> lit = std::vector<int>(128, 0);
  uint32_t now = 0, slot = 0; int in = 0, lost = 0, sent = 0, room, deafUntil;
  Panel(int r, int d) : room(r), deafUntil(d) {}
  void operator()(int n, int v) { sent++; if (now / 20 != slot) slot = now / 20, in = 0; if ((int)now < deafUntil || ++in > room) lost++; else lit[n] = v; }
};
static const int keys[] = {0x49, 0x50, 0x51, 0x52, 0x53, 0x23, 0x24, 0x25, 0x26, 0x09, 0x31, 0x35, 0x36, 0x37, 0x0B, 0x27, 0x28, 0x43, 0x7A, 0x34, 0x7B};
static int want(int n, uint32_t t) { return n == 0x35 ? (t / 250 % 2 ? 3 : 1) : n == 0x51 ? 3 : 1; }   // TAP lampeggia
static int wrong(Panel &p) { int w = 0; for (int n : keys) w += n != 0x35 && p.lit[n] != want(n, 0); return w; }
int main()
{
  int bad = 0;
  {                                                  // com'era: tutto insieme e mai piu'
    Panel p(4, 0); int sent[128]; memset(sent, -1, sizeof sent);
    for (uint32_t t = 0; t < 10000; t += 20) { p.now = t; for (int n : keys) if (sent[n] != want(n, t)) p(n, sent[n] = want(n, t)); }
    printf("before: %d buttons wrong after 10 s\n", wrong(p)); bad += !wrong(p);
  }
  for (int deaf : {0, 300, 1000})
  {
    Panel p(4, deaf); emu::Lights l; int ok = -1;
    auto send = [&](int n, int v) { p(n, v); };
    for (uint32_t t = 0; t < 10000; t += 20)
    {
      p.now = t; l.begin();
      for (int n : keys) l.set(n, want(n, t), send);
      l.repeat(t, send);
      if (wrong(p)) ok = -1; else if (ok < 0) ok = t;
    }
    printf("now, panel deaf for %4d ms: all right after %d ms, %.0f messages a second\n", deaf, ok, p.sent / 10.); bad += ok < 0 || ok > deaf + 2000;
  }
  puts(bad ? "FAILED" : "ok"); return bad;
}
