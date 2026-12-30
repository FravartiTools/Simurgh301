// Disegno a comandi: ogni immagine e' un elenco di rettangoli e scritte. Lo schermo e' diviso in celle;
// si ridisegnano (e si spediscono al pannello) solo quelle in cui l'elenco e' cambiato.
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <map>
#include <string>
#include <vector>

namespace emu
{
  class Canvas
  {
  public:
    void begin(SDL_Surface *target);
    void fill(int x, int y, int w, int h, uint32_t color);
    void text(int x, int y, int size, uint32_t color, const char *s, int align, int maxW); // align 0 sinistra, 1 centro, 2 destra
    void image(const uint32_t *px, int iw, int ih, int x, int y, int scale, uint32_t key = 0);               // i pixel devono restare validi fino a end(); key: il nome di un'immagine che non cambia, cosi' non si riguarda ogni volta
    const std::vector<SDL_Rect> &end();                                                    // zone cambiate

  private:
    enum { CW = 64, CH = 32 };
    struct Glyph { int w, h; std::vector<uint8_t> a; };
    struct Command { int kind; SDL_Rect r; uint32_t color, hash; int size; const uint32_t *px; std::string s; };
    SDL_Surface *surface = 0;
    std::vector<Command> list;
    size_t used = 0;
    std::vector<uint32_t> before, now;
    std::vector<SDL_Rect> dirty;
    std::map<int, TTF_Font *> fonts;
    std::map<int, Glyph> glyphs;
    TTF_Font *font(int size);
    const Glyph &glyph(int size, unsigned char c);
    int width(int size, const char *s);
    Command &add(int kind, int x, int y, int w, int h);
    void draw(const Command &c, const SDL_Rect &clip);
  };
}
