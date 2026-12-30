// Schermo DRM della MPC, usato dall'ER-301 e dal programma di avvio.
#pragma once
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>
#include <time.h>

struct LiveScreen
{
  int fd; uint32_t *pixels; int pitch; // in pixel
  LiveScreen() : fd(-1), pixels(0), pitch(0) {}
  static int io(int f, unsigned long req, void *a)
  {
    int r;
    do r = ioctl(f, req, a); while (r < 0 && (errno == EINTR || errno == EAGAIN));
    return r;
  }
  // Millisecondi dall'accensione, uguali per tutti i programmi: lo splash comincia in uno e finisce nell'altro
  static uint32_t clock() { timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return (uint32_t)(t.tv_sec * 1000ll + t.tv_nsec / 1000000); }
  // first: un'immagine gia' pronta (i pixel cosi' come sono in memoria), per non passare dal nero
  bool open(const char *path, int W = 1280, int H = 800, const char *first = 0)
  {
    int fd = ::open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0)
      return false;

    uint32_t conn = 0, crtc = 0, fb = 0;
    uint32_t conns[8] = {0}, crtcs[8] = {0};
    drm_mode_card_res res;
    memset(&res, 0, sizeof(res));
    if (io(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0 || !res.count_connectors || !res.count_crtcs)
    {
      close(fd);
      return false;
    }
    // Con conteggi maggiori della capacita' il kernel non copia nulla: ci si ferma a 8.
    if (res.count_connectors > 8 || res.count_crtcs > 8)
    {
      close(fd);
      return false;
    }
    res.connector_id_ptr = (uint64_t)(uintptr_t)conns;
    res.crtc_id_ptr = (uint64_t)(uintptr_t)crtcs;
    res.count_encoders = res.count_fbs = 0;
    if (io(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
    {
      close(fd);
      return false;
    }

    drm_mode_modeinfo mode;
    memset(&mode, 0, sizeof(mode));
    bool found = false;
    for (unsigned i = 0; i < res.count_connectors && i < 8 && !found; i++)
    {
      drm_mode_get_connector c;
      memset(&c, 0, sizeof(c));
      c.connector_id = conns[i];
      if (io(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0 || c.connection != 1 || !c.count_modes)
        continue;
      std::vector<drm_mode_modeinfo> modes(c.count_modes);
      uint32_t enc = c.encoder_id;
      drm_mode_get_connector d;
      memset(&d, 0, sizeof(d));
      d.connector_id = conns[i];
      d.count_modes = c.count_modes;
      d.modes_ptr = (uint64_t)(uintptr_t)modes.data();
      if (io(fd, DRM_IOCTL_MODE_GETCONNECTOR, &d) < 0)
        continue;
      for (size_t k = 0; k < modes.size() && !found; k++)
        if (modes[k].hdisplay == H && modes[k].vdisplay == W)
          mode = modes[k], found = true;
      if (!found)
        continue;
      conn = conns[i];
      crtc = crtcs[0];
      drm_mode_get_encoder e;
      memset(&e, 0, sizeof(e));
      e.encoder_id = enc;
      if (enc && io(fd, DRM_IOCTL_MODE_GETENCODER, &e) == 0 && e.crtc_id)
        crtc = e.crtc_id;
    }
    if (!found)
    {
      printf("live: screen %s: %u connectors, no %dx%d mode\n", path, res.count_connectors, H, W);
      close(fd);
      return false;
    }

    io(fd, DRM_IOCTL_SET_MASTER, 0);
    drm_mode_create_dumb cd;
    memset(&cd, 0, sizeof(cd));
    cd.width = H;
    cd.height = W;
    cd.bpp = 32;
    drm_mode_fb_cmd f;
    memset(&f, 0, sizeof(f));
    drm_mode_map_dumb md;
    void *map = MAP_FAILED;
    if (io(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) == 0)
    {
      memset(&f, 0, sizeof(f));
      f.width = H;
      f.height = W;
      f.pitch = cd.pitch;
      f.bpp = 32;
      f.depth = 24;
      f.handle = cd.handle;
      memset(&md, 0, sizeof(md));
      md.handle = cd.handle;
      if (io(fd, DRM_IOCTL_MODE_ADDFB, &f) == 0 && io(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) == 0)
        map = mmap64(0, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off64_t)md.offset);
    }
    if (map == MAP_FAILED)
    {
      printf("live: screen %s: video memory not available (%s)\n", path, strerror(errno));
      close(fd);
      return false;
    }
    memset(map, 0, cd.size);
    if (FILE *q = first ? fopen(first, "rb") : 0)
    {
      std::vector<char> all((size_t)cd.pitch * W);
      if (all.size() <= cd.size && fread(all.data(), 1, all.size(), q) == all.size() && fgetc(q) == EOF) memcpy(map, all.data(), all.size());
      fclose(q);
    }
    pixels = (uint32_t *)map;
    pitch = cd.pitch / 4;
    fb = f.fb_id;

    drm_mode_crtc c;
    memset(&c, 0, sizeof(c));
    c.crtc_id = crtc;
    c.fb_id = fb;
    c.set_connectors_ptr = (uint64_t)(uintptr_t)&conn;
    c.count_connectors = 1;
    c.mode = mode;
    c.mode_valid = 1;
    if (io(fd, DRM_IOCTL_MODE_SETCRTC, &c) < 0)
    {
      printf("live: screen %s: mode refused (%s)\n", path, strerror(errno));
      munmap(map, cd.size);
      pixels = 0;
      close(fd);
      return false;
    }
    this->fd = fd;
    printf("live: screen %s: %dx%d, crtc %u\n", path, mode.hdisplay, mode.vdisplay, crtc);
    fflush(stdout);
    return true;
  }
};
