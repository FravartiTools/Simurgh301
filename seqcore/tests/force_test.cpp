// Force: i messaggi veri del rapporto di Bank Side Leopards, e nessun tasto con due significati
#include "../../src/s/emu/ForceKeys.h"
#include <stdio.h>
#include <set>
int main()
{
  using namespace emu::force;
  int bad = 0;
  auto is = [&](const char *what, int got, int want) { if (got != want) printf("%s: %d, not %d\n", what, got, want), bad++; };
  is("bottom left", pad(0x36), 0), is("bottom right of 64", pad(0x3D), -1), is("top left", pad(0x6E), -1), is("top right", pad(0x75), -1);
  is("our last pad", pad(0x51), 15), is("fifth row", pad(0x56), -1);
  for (int n = 0; n < 128; n++) if (pad(n) >= 0) is("light under the finger", light(pad(n)), n - 0x36);
  is("knob 1", toMpc(0x53), 0x54), is("knob 8", toMpc(0x5A), 0x5B), is("wheel touch", toMpc(0x6F), -1);
  std::set<int> f;
  for (auto &k : keys) if (!f.insert(k[0]).second) printf("twice: %02x\n", k[0]), bad++;
  puts(bad ? "FAILED" : "ok"); return bad;
}
