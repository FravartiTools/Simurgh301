// Quale MPC e': tutto cio' che cambia da un modello all'altro sta qui. Dati dai sorgenti Linux e dall'SDK pubblicati da Akai / inMusic.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace emu
{
  struct Model
  {
    const char *code, *name;
    int id;          // nei messaggi del pannello
    int knobs;       // Q-Link
    int outs;        // uscite di linea
    bool dim;        // le luci dei tasti hanno il mezzo tono
    int cv;          // uscite CV/gate
    bool original;   // MPC Live mk1: il percorso provato, non si tocca

    bool force() const { return id == 0x40; }
    bool key37() const { return id == 0x57; }        // con tastiera e leve, sul canale 16 della porta Private
    static const Model &here()
    {
      static const Model all[] = {
          {"ACV8", "MPC Live", 0x3B, 4, 6, true, 0, true},   {"ACVB", "MPC Live II", 0x47, 4, 6, true, 8, false},
          {"ACV5", "MPC X", 0x3A, 16, 8, false, 8, false},   {"ACV5S", "MPC X SE", 0x3A, 16, 8, false, 8, false},
          {"ACVA", "MPC One", 0x46, 4, 2, true, 8, false},   {"ACVA2", "MPC One+", 0x56, 4, 2, true, 8, false},
          {"ADA2", "Force", 0x40, 8, 4, true, 0, false},     // i CV della Force: da capire
          {"ACVR", "MPC Key 37", 0x57, 4, 2, true, 0, false}};   // dal rapporto e dal video di DustFace (1/1/2027)
      static const Model *found = 0;
      if (!found)
      {
        const char *e = getenv("ER301_MODEL");
        const std::string c = e ? e : text("/sys/firmware/devicetree/base/inmusic,product-code");
        found = &all[0];
        for (const Model &m : all)
          if (c == m.code)
            found = &m;
      }
      return *found;
    }

    // Pannello montato a 270 gradi (Live, One) o a 90 (X): lo dice la macchina. rotation.txt e touch.txt lo correggono a mano.
    static int rotation(const char *variable)
    {
      const char *e = getenv(variable);
      if (e && (atoi(e) == 90 || atoi(e) == 270))
        return atoi(e);
      uint8_t b[4] = {0};
      if (FILE *f = fopen("/sys/firmware/devicetree/base/inmusic,panel-rotation", "rb"))
      {
        if (fread(b, 1, 4, f) != 4)
          b[3] = b[2] = 0;
        fclose(f);
      }
      return (b[2] << 8 | b[3]) == 90 ? 90 : 270;
    }

    static std::string text(const std::string &path)
    {
      char b[128] = "";
      if (FILE *f = fopen(path.c_str(), "rb"))
      {
        const size_t n = fread(b, 1, sizeof b - 1, f);
        b[n] = 0;
        fclose(f);
      }
      std::string s = b;                             // fino al primo zero
      while (!s.empty() && (unsigned char)s.back() <= 32)
        s.pop_back();
      return s;
    }
    static std::string usbId(int card) { return text("/proc/asound/card" + std::to_string(card) + "/usbid"); }
    // Il pannello (pad, tasti, manopole e prese DIN): "MPC X Controller", "MPC Live II", "MPC One MIDI"...
    bool panelCard(int card, const std::string &cardName) const
    {
      char want[16];
      snprintf(want, sizeof want, "09e8:%04x", id);
      const std::string u = usbId(card);
      if (!u.empty() && u == want)
        return true;
      if (cardName.find("MPC") == std::string::npos)
        return false;
      if (cardName.find("Controller") != std::string::npos)
        return true;
      return !original && u.compare(0, 7, "09e8:00") == 0;
    }
    // La scheda audio interna: USB "09e8:20xx" su Live e X, il codec "ACVA" sulla One, "ACVR" sulla Key 37, "ADA2" sulla Force
    bool audioCard(int card, const std::string &cardName) const
    {
      char want[16];
      snprintf(want, sizeof want, "09e8:%04x", 0x2000 + id);
      return usbId(card) == want || cardName.compare(0, 3, "ACV") == 0 || (force() && cardName.compare(0, 4, "ADA2") == 0) || (cardName.find("MPC") != std::string::npos && cardName.find("Audio") != std::string::npos);
    }
  };
}
