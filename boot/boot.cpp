// Avvio: mostra subito una schermata e scompatta pack.bin in RAM.  boot <pack.bin> <cartella> [splash.png ...]
// Vale il primo splash.png che si legge (fino a 1280x800); se non ce n'e' nessuno, il logo dentro pack.bin
#include "../src/s/emu/LiveScreen.h"
#include "../src/s/emu/Model.h"
#include "../src/s/libs/lodepng/lodepng.h"
#include "guard.h"
#include <stdlib.h>
#include <string>
#include <sys/stat.h>

static LiveScreen scr;
static bool flip = false;
static std::vector<uint32_t> copy; // la stessa immagine in memoria: quella dello schermo e' lentissima da rileggere
static void px(int x, int y, uint32_t c)
{
  if (scr.pixels && x >= 0 && y >= 0 && x < 1280 && y < 800)
  {
    const size_t k = (size_t)(flip ? x : 1279 - x) * scr.pitch + (flip ? 799 - y : y);
    scr.pixels[k] = copy[k] = c;
  }
}
static int barX = 340, barY = 520, barW = 600, barH = 16;
static uint32_t barC = 0xF0B020;
static void bar(int from, int to)
{
  for (int x = from; x < to; x++)
    for (int y = barY; y < barY + barH; y++)
      px(barX + x, y, barC);
}
// Un'immagine sbagliata non deve mai fermare l'avvio: prima la misura, poi il resto
static bool splash(const char *path)
{
  struct stat st;
  if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size < 60 || st.st_size > (8 << 20))
    return false;
  std::vector<unsigned char> file, out;
  unsigned w = 0, h = 0, e = lodepng::load_file(file, path);
  lodepng::State state;
  if (!e) e = lodepng_inspect(&w, &h, &state, file.data(), file.size());
  if (e || !w || !h || w > 1280 || h > 800)
  {
    printf("splash: %s: %s\n", path, e ? lodepng_error_text(e) : "larger than 1280 x 800");
    return false;
  }
  e = lodepng::decode(out, w, h, file);
  if (e || out.size() != (size_t)w * h * 4)
  {
    printf("splash: %s: %s\n", path, lodepng_error_text(e));
    return false;
  }
  const int x0 = (1280 - w) / 2, y0 = (800 - h) / 2;
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++)
    {
      const unsigned char *q = &out[(y * w + x) * 4];
      px(x0 + x, y0 + y, (q[0] * q[3] / 255) << 16 | (q[1] * q[3] / 255) << 8 | q[2] * q[3] / 255);
    }
  barX = 48, barY = 732, barW = 1184, barH = 12, barC = 0xFF8A1A;
  for (int x = barX; x < barX + barW; x++)
    for (int y = barY; y < barY + barH; y++)
      px(x, y, 0x343434);
  printf("splash: %s\n", path);
  return true;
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
  if (!strcmp(argv[1], "--guard"))
  {
    Guard::lock(argv[2]);                            // anche se non riesce si parte: l'app da sola su quei dischi non scrive
    fflush(stdout);
    if (argc > 3) execv(argv[3], argv + 3);
    return 127;
  }
  flip = emu::Model::rotation("ER301_LIVE_ROTATION") == 90;
  // L'app MPC puo' impiegare un momento a lasciare lo schermo
  for (int i = 0; i < 15 && !scr.pixels; i++)
    if (!scr.open("/dev/dri/card0") && !scr.open("/dev/dri/card1"))
    {
      if (access("/dev/dri", F_OK))
        break;
      usleep(100000);
    }
  const char *test = getenv("ER301_BOOT_TEST");      // prova senza schermo: l'immagine finisce solo in splash.raw
  std::vector<uint32_t> fake;
  if (!scr.pixels && test)
    fake.resize(800 * 1280), scr.pixels = fake.data(), scr.pitch = 800;
  if (scr.pixels)
    copy.assign((size_t)scr.pitch * 1280, 0);
  const uint32_t since = LiveScreen::clock();
  FILE *f = fopen(argv[1], "rb");
  if (!f)
    return 3;
  uint32_t h[4]; // "ER3P", byte totali, larghezza e altezza del logo
  if (fread(h, 4, 4, f) != 4 || h[0] != 0x50335245 || h[2] > 1280 || h[3] > 400)
    return 4;
  std::vector<uint8_t> logo(h[2] * h[3]);
  if (fread(logo.data(), 1, logo.size(), f) != logo.size())
    return 4;
  bool drawn = false;
  for (int i = 3; i < argc && !drawn && scr.pixels; i++)
    drawn = splash(argv[i]);
  if (!drawn)
  {
    for (uint32_t y = 0; y < h[3]; y++)
      for (uint32_t x = 0; x < h[2]; x++)
        px((1280 - h[2]) / 2 + x, 280 + y, logo[y * h[2] + x] * 0x010101u);
    for (int x = 338; x < 942; x++)
      px(x, 518, 0x606060), px(x, 537, 0x606060);
  }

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
      int w = (int)((uint64_t)barW * done / (h[1] ? h[1] : 1));
      bar(shown, w);
      shown = w;
    }
    if (fclose(o))
      return 6;
    chmod(path.c_str(), e[1]);
  }
  printf("startup: %u KB copied to RAM\n", done / 1024);
  if (!scr.pixels)
    return 0;
  // L'immagine passa al programma: una copia dei pixel, e da quando e' sullo schermo
  const std::string dir = argv[2], raw = dir + "/splash.raw", over = dir + "/splash.done";
  if (FILE *o = fopen(raw.c_str(), "wb"))
  {
    const bool good = fwrite(copy.data(), 4, copy.size(), o) == copy.size();
    if (fclose(o) || !good)
      remove(raw.c_str());
  }
  if (FILE *o = fopen((dir + "/splash.at").c_str(), "w"))
    fprintf(o, "%u\n", since ? since : 1), fclose(o);
  // Chiudendo lo schermo l'immagine sparirebbe: un figlio lo tiene aperto, senza piu' comandarlo, finche' il programma non prende il suo posto
  if (scr.fd < 0 || LiveScreen::io(scr.fd, DRM_IOCTL_DROP_MASTER, 0) < 0)
    return 0;
  fflush(stdout);
  if (fork() == 0)
  {
    for (int i = 0; i < 3; i++)
      close(i);
    for (int i = 0; i < 300 && access(over.c_str(), F_OK) && !access(dir.c_str(), F_OK); i++)
      usleep(50000);
    _exit(0);
  }
  return 0;
}
