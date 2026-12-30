#include <emu/Canvas.h>
#include <algorithm>

namespace emu
{
  static uint32_t mixin(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u ^ (h >> 15); }

  void Canvas::begin(SDL_Surface *target)
  {
    if (surface != target)
      before.clear();
    surface = target;
    used = 0;
  }
  Canvas::Command &Canvas::add(int kind, int x, int y, int w, int h)
  {
    if (used == list.size())
      list.emplace_back();
    Command &c = list[used++]; // riusare le voci evita di allocare a ogni immagine
    c.kind = kind;
    c.r = {x, y, w, h};
    return c;
  }
  void Canvas::fill(int x, int y, int w, int h, uint32_t color)
  {
    if (w > 0 && h > 0)
      add(0, x, y, w, h).color = color;
  }
  void Canvas::image(const uint32_t *px, int iw, int ih, int x, int y, int scale, uint32_t key)
  {
    Command &c = add(2, x, y, iw * scale, ih * scale);
    c.px = px;
    c.size = scale;
    c.color = iw;
    uint32_t h = 2166136261u;
    if (key) h = mixin(mixin(h, key), x * 4099 + y);
    else
      for (int i = 0; i < iw * ih; i++)
        h = mixin(h, px[i]);
    c.hash = h;
  }
  void Canvas::text(int x, int y, int size, uint32_t color, const char *s, int align, int maxW)
  {
    if (!*s || !font(size))
      return;
    std::string t = s;
    int w = width(size, s);
    while (maxW && t.size() > 1 && w > maxW)
    {
      t.erase(t.size() - 1);
      w = width(size, t.c_str());
    }
    Command &c = add(1, align == 0 ? x : align == 1 ? x - w / 2 : x - w, y, w, TTF_FontHeight(font(size)));
    c.color = color;
    c.size = size;
    c.s.swap(t);
    uint32_t h = mixin(mixin(size, color), x * 4099 + y);
    for (char k : c.s)
      h = mixin(h, (unsigned char)k);
    c.hash = h;
  }

  TTF_Font *Canvas::font(int size)
  {
    auto i = fonts.find(size);
    if (i != fonts.end())
      return i->second;
    if (!TTF_WasInit())
      TTF_Init();
    return fonts[size] = TTF_OpenFont("libs/SDL_FontCache/test/fonts/FreeSans.ttf", size);
  }
  const Canvas::Glyph &Canvas::glyph(int size, unsigned char ch)
  {
    if (ch < 32 || ch > 126)
      ch = '?';
    Glyph &g = glyphs[size << 8 | ch];
    if (!g.a.empty() || g.w)
      return g;
    char t[2] = {(char)ch, 0};
    SDL_Color white = {255, 255, 255, 255};
    g.w = 1;
    g.h = 0;
    if (SDL_Surface *s = TTF_RenderUTF8_Blended(font(size), t, white))
    {
      g.w = s->w;
      g.h = s->h;
      g.a.resize(g.w * g.h);
      for (int y = 0; y < g.h; y++)
        for (int x = 0; x < g.w; x++)
          g.a[y * g.w + x] = ((uint32_t *)((uint8_t *)s->pixels + y * s->pitch))[x] >> 24;
      SDL_FreeSurface(s);
    }
    return g;
  }
  int Canvas::width(int size, const char *s)
  {
    int w = 0;
    for (; *s; s++)
      w += glyph(size, *s).w;
    return w;
  }

  void Canvas::draw(const Command &c, const SDL_Rect &clip)
  {
    SDL_Rect r;
    if (!SDL_IntersectRect(&c.r, &clip, &r))
      return;
    const int pitch = surface->pitch / 4;
    uint32_t *base = (uint32_t *)surface->pixels;
    if (c.kind == 0)
    {
      for (int y = r.y; y < r.y + r.h; y++)
        std::fill(base + y * pitch + r.x, base + y * pitch + r.x + r.w, c.color);
    }
    else if (c.kind == 2)
    {
      for (int y = r.y; y < r.y + r.h; y++)
      {
        const uint32_t *s = c.px + (y - c.r.y) / c.size * c.color;
        for (int x = r.x; x < r.x + r.w; x++)
          base[y * pitch + x] = s[(x - c.r.x) / c.size];
      }
    }
    else
    {
      int gx = c.r.x;
      const uint32_t cr = c.color >> 16 & 255, cg = c.color >> 8 & 255, cb = c.color & 255;
      for (char ch : c.s)
      {
        const Glyph &g = glyph(c.size, ch);
        int x0 = std::max(gx, r.x), x1 = std::min(gx + g.w, r.x + r.w), y1 = std::min(c.r.y + g.h, r.y + r.h);
        for (int y = r.y; y < y1 && x0 < x1; y++)
        {
          const uint8_t *a = g.a.data() + (y - c.r.y) * g.w - gx;
          uint32_t *d = base + y * pitch;
          for (int x = x0; x < x1; x++)
            if (uint32_t k = a[x])
            {
              uint32_t p = d[x], n = 255 - k;
              d[x] = (cr * k + (p >> 16 & 255) * n) / 255 << 16 | (cg * k + (p >> 8 & 255) * n) / 255 << 8 | (cb * k + (p & 255) * n) / 255;
            }
        }
        gx += g.w;
      }
    }
  }

  const std::vector<SDL_Rect> &Canvas::end()
  {
    const int cols = (surface->w + CW - 1) / CW, rows = (surface->h + CH - 1) / CH;
    const SDL_Rect all = {0, 0, surface->w, surface->h};
    now.assign(cols * rows, 0);
    for (size_t i = 0; i < used; i++)
    {
      const Command &c = list[i];
      SDL_Rect r;
      if (!SDL_IntersectRect(&c.r, &all, &r))
        continue;
      for (int y = r.y / CH; y <= (r.y + r.h - 1) / CH; y++)
        for (int x = r.x / CW; x <= (r.x + r.w - 1) / CW; x++)
        {
          uint32_t &h = now[y * cols + x];
          if (c.kind)
          {
            h = mixin(h, c.hash);
            continue;
          }
          // Per i rettangoli conta solo la parte dentro la cella
          int x0 = std::max(r.x - x * CW, 0), y0 = std::max(r.y - y * CH, 0), x1 = std::min(r.x + r.w - x * CW, (int)CW), y1 = std::min(r.y + r.h - y * CH, (int)CH);
          bool whole = !x0 && !y0 && x1 == CW && y1 == CH;
          h = mixin(mixin(whole ? 7 : h, x0 | y0 << 8 | x1 << 16 | y1 << 24), c.color + 1);
        }
    }
    dirty.clear();
    bool first = before.size() != now.size();
    for (int y = 0; y < rows; y++)
      for (int x = 0; x < cols; x++)
      {
        if (!first && before[y * cols + x] == now[y * cols + x])
          continue;
        SDL_Rect cell = {x * CW, y * CH, CW, std::min((int)CH, surface->h - y * CH)};
        if (!dirty.empty() && dirty.back().y == cell.y && dirty.back().x + dirty.back().w == cell.x)
          dirty.back().w += CW;
        else
          dirty.push_back(cell);
      }
    before.swap(now);
    for (const SDL_Rect &d : dirty)
      for (size_t i = 0; i < used; i++)
        draw(list[i], d);
    return dirty;
  }
}
