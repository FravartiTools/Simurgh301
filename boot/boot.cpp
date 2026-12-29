// Avvio: mostra subito una schermata e scompatta pack.bin in RAM.  boot <pack.bin> <cartella>
#include "../src/s/emu/LiveScreen.h"
#include "../src/s/emu/Model.h"
#include <stdlib.h>
#include <string>
#include <sys/stat.h>

static LiveScreen scr;
static bool flip = false;
static void px(int x, int y, uint32_t c)
{
  if (scr.pixels && x >= 0 && y >= 0 && x < 1280 && y < 800)
    scr.pixels[(flip ? x : 1279 - x) * scr.pitch + (flip ? 799 - y : y)] = c;
}
static void bar(int from, int to)
{
  for (int x = from; x < to; x++)
    for (int y = 520; y < 536; y++)
      px(340 + x, y, 0xF0B020);
}
static bool dirs(const std::string &p)
{
  for (size_t i = 1; (i = p.find('/', i)) != std::string::npos; i++)
    mkdir(p.substr(0, i).c_str(), 0755);
  return true;
}
int main(int argc, char **argv)
{
  if (argc < 3)
    return 2;
  flip = emu::Model::rotation("ER301_LIVE_ROTATION") == 90;
  // L'app MPC puo' impiegare un momento a lasciare lo schermo
  for (int i = 0; i < 15 && !scr.pixels; i++)
    if (!scr.open("/dev/dri/card0") && !scr.open("/dev/dri/card1"))
    {
      if (access("/dev/dri", F_OK))
        break;
      usleep(100000);
    }
  FILE *f = fopen(argv[1], "rb");
  if (!f)
    return 3;
  uint32_t h[4]; // "ER3P", byte totali, larghezza e altezza del logo
  if (fread(h, 4, 4, f) != 4 || h[0] != 0x50335245 || h[2] > 1280 || h[3] > 400)
    return 4;
  std::vector<uint8_t> logo(h[2] * h[3]);
  if (fread(logo.data(), 1, logo.size(), f) != logo.size())
    return 4;
  for (uint32_t y = 0; y < h[3]; y++)
    for (uint32_t x = 0; x < h[2]; x++)
      px((1280 - h[2]) / 2 + x, 280 + y, logo[y * h[2] + x] * 0x010101u);
  for (int x = 338; x < 942; x++)
    px(x, 518, 0x606060), px(x, 537, 0x606060);

  std::vector<char> buf(1 << 20);
  uint32_t done = 0;
  int shown = 0;
  while (true)
  {
    uint32_t e[3]; // lunghezza nome, permessi, dimensione
    if (fread(e, 4, 3, f) != 3)
      return 5;
    if (!e[0])
      break;
    if (e[0] > 1000)
      return 5;
    std::string name(e[0], 0);
    if (fread(&name[0], 1, e[0], f) != e[0] || name.find("..") != std::string::npos || name[0] == '/')
      return 5;
    std::string path = std::string(argv[2]) + "/" + name;
    dirs(path);
    FILE *o = fopen(path.c_str(), "wb");
    if (!o)
      return 6;
    for (uint32_t left = e[2]; left;)
    {
      size_t n = fread(buf.data(), 1, left < buf.size() ? left : buf.size(), f);
      if (!n || fwrite(buf.data(), 1, n, o) != n)
        return 6;
      left -= n;
      done += n;
      int w = (int)(600ull * done / (h[1] ? h[1] : 1));
      bar(shown, w);
      shown = w;
    }
    if (fclose(o))
      return 6;
    chmod(path.c_str(), e[1]);
  }
  printf("startup: %u KB copied to RAM\n", done / 1024);
  return 0;
}
