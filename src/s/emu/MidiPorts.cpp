#include <emu/Model.h>
#include <emu/MidiPorts.h>
#include <emu/LinkPeer.h>
#ifdef __linux__
#include <alsa/asoundlib.h>
#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <ifaddrs.h>
#include <math.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <time.h>
#include <unistd.h>

#define SAY(...) do { printf("live: " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

namespace emu
{
  // MIDI via rete: nella MPC lo fa un servizio di Akai (az01-network-midi) che non dipende dall'app e resta acceso. Offre porte
  // virtuali a coppie: la 2 e' quella che l'app chiama Remote e il computer Akai_Force_MPC; la 1 e' il controllo di Ableton Live
  void MidiPorts::findNetwork(std::vector<Found> &all)
  {
    static snd_seq_t *look = 0;
    static uint32_t tries = 0;
    if (!look && (tries++ % 15 || snd_seq_open(&look, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0))
    {
      look = 0;
      return;
    }
    snd_seq_client_info_t *c;
    snd_seq_port_info_t *p;
    snd_seq_client_info_alloca(&c);
    snd_seq_port_info_alloca(&p);
    snd_seq_client_info_set_client(c, -1);
    while (snd_seq_query_next_client(look, c) >= 0)
    {
      const int id = snd_seq_client_info_get_client(c);
      if (snd_seq_client_info_get_type(c) != SND_SEQ_USER_CLIENT) continue;
      int to = -1, from = -1;
      snd_seq_port_info_set_client(p, id);
      snd_seq_port_info_set_port(p, -1);
      while (snd_seq_query_next_port(look, p) >= 0)
      {
        const std::string n = snd_seq_port_info_get_name(p);
        const unsigned can = snd_seq_port_info_get_capability(p);
        if (n == "Virtual MIDI Output 2" && can & SND_SEQ_PORT_CAP_SUBS_WRITE) to = snd_seq_port_info_get_port(p);
        if (n == "Virtual MIDI Input 2" && can & SND_SEQ_PORT_CAP_SUBS_READ) from = snd_seq_port_info_get_port(p);
      }
      if (to < 0 && from < 0) continue;
      char hw[40];
      snprintf(hw, sizeof hw, "net:%d,%d,%d", id, to, from);
      all.push_back({"WIFI REMOTE", hw, id, to, from, from >= 0, to >= 0});
      return;
    }
  }
  bool MidiPorts::openNetwork(Port &p, bool in, bool out)
  {
    int r = snd_seq_open(&p.seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK);
    if (r < 0) { p.seq = 0; SAY("midi: network: %s", snd_strerror(r)); return false; }
    snd_seq_set_client_name(p.seq, "Simurgh301");
    p.mine = snd_seq_create_simple_port(p.seq, "Remote", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE, SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (p.mine >= 0 && (r = snd_midi_event_new(1024, &p.code)) >= 0)
    {
      snd_midi_event_no_status(p.code, 1);           // niente running status
      if (out) r = snd_seq_connect_to(p.seq, p.mine, p.card, p.device);
      if (r >= 0 && in) r = snd_seq_connect_from(p.seq, p.mine, p.card, p.sub);
      if (r >= 0) return true;
    }
    SAY("midi: network: %s", snd_strerror(p.mine < 0 ? p.mine : r));
    close(p);
    return false;
  }
  void MidiPorts::close(Port &p)
  {
    if (p.in) snd_rawmidi_close(p.in);
    if (p.out) snd_rawmidi_close(p.out);
    if (p.code) snd_midi_event_free(p.code);
    if (p.seq) snd_seq_close(p.seq);
    p.in = p.out = 0, p.code = 0, p.seq = 0;
  }
  ssize_t MidiPorts::read(Port &p, uint8_t *b, int n)
  {
    if (p.in) return snd_rawmidi_read(p.in, b, n);
    if (!p.seq || p.sub < 0) return -EAGAIN;
    for (;;)
    {
      snd_seq_event_t *e = 0;
      const int r = snd_seq_event_input(p.seq, &e);
      if (r == -ENOSPC) continue;                    // troppi tutti insieme: qualcuno si e' perso, si va avanti
      if (r < 0 || !e) return r < 0 ? r : -EAGAIN;
      const long k = snd_midi_event_decode(p.code, b, n, e);
      if (k > 0) return k;                           // il resto (porte collegate, staccate) non e' MIDI
    }
  }

  std::vector<MidiPorts::Found> MidiPorts::find()
  {
    std::vector<Found> all;
    if (Model::here().key37()) all.push_back({"KEYBOARD", "panel", -1, 0, 0, true, false});
    for (int card = -1; !snd_card_next(&card) && card >= 0;)
    {
      snd_ctl_t *ctl;
      char hw[40];
      snprintf(hw, sizeof hw, "hw:%d", card);
      if (snd_ctl_open(&ctl, hw, SND_CTL_NONBLOCK) < 0)
        continue;
      char *cn = 0;
      std::string cardName = snd_card_get_name(card, &cn) < 0 ? "?" : cn;
      free(cn);
      for (int dev = -1; !snd_ctl_rawmidi_next_device(ctl, &dev) && dev >= 0;)
      {
        std::vector<Found> here;
        for (int way = 0; way < 2; way++)
        {
          snd_rawmidi_info_t *info;
          snd_rawmidi_info_alloca(&info);
          snd_rawmidi_info_set_device(info, dev);
          snd_rawmidi_info_set_stream(info, way ? SND_RAWMIDI_STREAM_OUTPUT : SND_RAWMIDI_STREAM_INPUT);
          snd_rawmidi_info_set_subdevice(info, 0);
          if (snd_ctl_rawmidi_info(ctl, info) < 0)
            continue;
          const int subs = std::min(16u, snd_rawmidi_info_get_subdevices_count(info));
          for (int sub = 0; sub < subs; sub++)
          {
            snd_rawmidi_info_set_subdevice(info, sub);
            if (snd_ctl_rawmidi_info(ctl, info) < 0)
              continue;
            const char *sn = snd_rawmidi_info_get_subdevice_name(info), *dn = snd_rawmidi_info_get_name(info);
            std::string name = sn && *sn ? sn : dn && *dn ? dn : cardName;
            if (subs > 1 && !(sn && *sn)) name += " " + std::to_string(sub + 1);
            auto same = std::find_if(here.begin(), here.end(), [&](const Found &f) { return f.sub == sub; });
            if (same == here.end())
            {
              snprintf(hw, sizeof hw, "hw:%d,%d,%d", card, dev, sub);
              here.push_back({name, hw, card, dev, sub, false, false});
              same = here.end() - 1;
            }
            (way ? same->out : same->in) = true;
          }
        }
        for (Found &f : here)
        {
          // Sulla scheda della MPC le prime due sono il pannello (Public e Private), poi le prese DIN
          if (Model::here().panelCard(card, cardName))
          {
            if (f.sub < 2) continue;
            const size_t at = f.name.find("Port ");     // la X ha due ingressi e quattro uscite, la One una sola coppia
            const char letter = at != std::string::npos && at + 5 < f.name.size() && f.name[at + 5] >= 'A' && f.name[at + 5] <= 'H' ? f.name[at + 5] : 'A' + f.sub - 2;
            f.name = std::string("DIN ") + letter;
          }
          for (char &c : f.name) if ((unsigned char)c < 32) c = ' ';
          if (f.name.size() > 40) f.name.resize(40);
          int twin = 1;                              // due uguali attaccate insieme
          const std::string base = f.name;
          while (std::any_of(all.begin(), all.end(), [&](const Found &o) { return o.name == f.name; }))
            f.name = base + " #" + std::to_string(++twin);
          all.push_back(f);
        }
      }
      snd_ctl_close(ctl);
    }
    findNetwork(all);
    return all;
  }

  void MidiPorts::scan()
  {
    const std::vector<Found> all = find();
    std::vector<Port *> gone, fresh;
    pthread_mutex_lock(&mutex);
    for (size_t i = ports.size(); i-- > 0;)
      if (ports[i]->dead || std::none_of(all.begin(), all.end(), [&](const Found &f) { return f.hw == ports[i]->hw && f.name == ports[i]->name; }))
        gone.push_back(ports[i]), ports.erase(ports.begin() + i);
    std::vector<Found> open;
    for (const Found &f : all)
      if (ports.size() + open.size() < midi::Hub::MaxPorts && std::none_of(ports.begin(), ports.end(), [&](Port *p) { return p->hw == f.hw; }))
        open.push_back(f);
    if (!gone.empty()) publish();
    pthread_mutex_unlock(&mutex);
    for (Port *p : gone)
    {
      SAY("midi: removed \"%s\" (%s)", p->name.c_str(), p->hw.c_str());
      close(*p);
      delete p;
    }
    for (const Found &f : open)
    {
      Port *p = new Port{f.name, f.hw, f.card, f.device, f.sub, 0, 0, false, {}, 0, 0, 0};
      const bool net = f.hw.compare(0, 4, "net:") == 0;
      const int r = f.hw == "panel" ? 0 : net ? (openNetwork(*p, f.in, f.out) ? 0 : -EIO) : snd_rawmidi_open(f.in ? &p->in : 0, f.out ? &p->out : 0, f.hw.c_str(), SND_RAWMIDI_NONBLOCK);
      static std::vector<std::string> told;          // una porta occupata si riprova, ma nel log va una volta sola
      if (r >= 0 || std::find(told.begin(), told.end(), f.hw) == told.end())
        SAY("midi: \"%s\" %s %s%s: %s", f.name.c_str(), f.hw.c_str(), f.in ? "in " : "", f.out ? "out" : "", r < 0 ? snd_strerror(r) : "open");
      if (r < 0) { told.push_back(f.hw); delete p; continue; }
      if (p->in)
      {
        uint8_t junk[256];
        while (snd_rawmidi_read(p->in, junk, sizeof junk) > 0) {}
      }
      fresh.push_back(p);
    }
    if (!fresh.empty())
    {
      pthread_mutex_lock(&mutex);
      ports.insert(ports.end(), fresh.begin(), fresh.end());
      publish();
      pthread_mutex_unlock(&mutex);
    }
  }
  void MidiPorts::keyboard(const uint8_t *m, int n)
  {
    if (!running) return;
    pthread_mutex_lock(&mutex);
    if (keys.size() < 1024) keys.insert(keys.end(), m, m + n);
    pthread_mutex_unlock(&mutex);
  }
  void MidiPorts::publish()                          // con il mutex: gli indici di Hub sono quelli di ports
  {
    std::vector<std::string> n;
    for (Port *p : ports) n.push_back(p->name);
    hub->setPorts(n);
  }

  void MidiPorts::write(Port &p, const uint8_t *b, int n)
  {
    if ((!p.out && !(p.seq && p.device >= 0)) || p.dead)
      return;
    // Il tempo passa davanti a cio' che aspetta
    if (n == 1 && b[0] >= 0xF8 && !p.wait.empty()) p.wait.push_front(b[0]);
    else p.wait.insert(p.wait.end(), b, b + n);
    if (p.wait.size() > 4096) p.wait.clear();
    while (p.seq && !p.wait.empty())
    {
      // Un messaggio intero alla volta; se la rete non ne vuole altri, aspetta li'
      snd_seq_event_t e;
      size_t k = 0;
      int whole = 0;
      snd_seq_ev_clear(&e);
      snd_midi_event_reset_encode(p.code);
      while (k < p.wait.size() && !(whole = snd_midi_event_encode_byte(p.code, p.wait[k], &e))) k++;
      if (whole == 1)
      {
        snd_seq_ev_set_source(&e, p.mine);
        snd_seq_ev_set_subs(&e);
        snd_seq_ev_set_direct(&e);
        const int r = snd_seq_event_output_direct(p.seq, &e);
        if (r == -EAGAIN || r == -ENOMEM) return;
        if (r < 0) { p.dead = true; return; }
      }
      p.wait.erase(p.wait.begin(), p.wait.begin() + std::min(k + 1, p.wait.size()));
    }
    while (!p.wait.empty())
    {
      uint8_t part[64];
      const int k = (int)std::min<size_t>(sizeof part, p.wait.size());
      std::copy(p.wait.begin(), p.wait.begin() + k, part);
      const ssize_t w = snd_rawmidi_write(p.out, part, k);
      if (w <= 0) { if (w != -EAGAIN) p.dead = true; break; }
      p.wait.erase(p.wait.begin(), p.wait.begin() + w);
    }
  }

  // Un solo thread per entrare e uscire: si sveglia quando arriva un byte o quando tocca al prossimo messaggio
  void MidiPorts::play()
  {
    std::vector<midi::Bytes> out;
    out.reserve(512);
    pollfd fd[64];
    uint8_t buf[256];
    while (running)
    {
      int n = 0;
      pthread_mutex_lock(&mutex);
      for (Port *p : ports)
        if (p->in && !p->dead && n < 60)
          n += snd_rawmidi_poll_descriptors(p->in, fd + n, 4);
        else if (p->seq && !p->dead && n < 60)
          n += snd_seq_poll_descriptors(p->seq, fd + n, 4, POLLIN);
      pthread_mutex_unlock(&mutex);
      // L'audio prepara i messaggi alcuni ms prima: guardare la coda ogni millisecondo basta sempre
      const double wait = std::min(std::max(hub->next() - midi::Hub::now(), 0.0), 0.001);
      timespec ts = {0, (long)(wait * 1e9)};
      ::ppoll(fd, n, &ts, 0);
      const double t = midi::Hub::now();
      out.clear();
      pthread_mutex_lock(&mutex);
      for (size_t i = 0; i < ports.size() && !keys.empty(); i++)
        if (ports[i]->hw == "panel")
        {
          for (uint8_t b : keys) hub->receive((int)i, b, t, out);
          keys.clear();
        }
      for (size_t i = 0; i < ports.size(); i++)
        if ((ports[i]->in || ports[i]->seq) && !ports[i]->dead)
        {
          ssize_t got;
          while ((got = read(*ports[i], buf, sizeof buf)) > 0)
            for (ssize_t k = 0; k < got; k++)
              hub->receive((int)i, buf[k], t, out);
          if (got < 0 && got != -EAGAIN)
            ports[i]->dead = true;                   // staccata
        }
      hub->run(t + 0.00005, out);
      for (const midi::Bytes &m : out)
        if (m.port < (int)ports.size())
          write(*ports[m.port], m.b, m.n);
      for (Port *p : ports)
        if (!p->wait.empty())
          write(*p, 0, 0);
      pthread_mutex_unlock(&mutex);
    }
  }
  void *MidiPorts::ioThread(void *x) { prctl(PR_SET_TIMERSLACK, 1000); ((MidiPorts *)x)->play(); return 0; }
  void MidiPorts::session()
  {
    static int seen = -1;
    const bool want = hub->linked();
    if (want && !link)
      hub->session = link = new LinkPeer();          // resta fino all'uscita: il thread audio puo' averlo in mano
    if (link && link->enabled() != want)
    {
      link->enable(want);
      seen = -1;
      SAY("link: %s", want ? "on" : "off");
    }
    if (want && seen != hub->peers)
      SAY("link: %d devices", seen = hub->peers);
  }
  void *MidiPorts::watchThread(void *x)
  {
    MidiPorts *m = (MidiPorts *)x;
    SAY("%s", describe().c_str());
    for (int i = 0; m->running; i++, usleep(100000))
    {
      if (i % 20 == 0) m->scan();
      m->session();
    }
    return 0;
  }

  void MidiPorts::start()
  {
    hub = midi::Hub::current();
    if (!hub || running)
      return;
    running = true;
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(&mutex, &a);
    hasIo = !pthread_create(&io, 0, ioThread, this);
    if (hasIo)
    {
      sched_param sp;
      sp.sched_priority = 55;
      pthread_setschedparam(io, SCHED_FIFO, &sp);
    }
    hasWatch = !pthread_create(&watch, 0, watchThread, this);
  }
  void MidiPorts::stop()
  {
    if (!running)
      return;
    running = false;
    if (hasWatch) pthread_join(watch, 0);
    if (hasIo) pthread_join(io, 0);
    if (link) link->enable(false);
    std::vector<midi::Bytes> out;
    hub->run(1e17, out);
    hub->panic(out);
    for (const midi::Bytes &m : out)
      if (m.port < (int)ports.size())
        write(*ports[m.port], m.b, m.n);
    for (Port *p : ports)
    {
      for (int i = 0; i < 100 && (p->out || p->seq) && !p->wait.empty() && !p->dead; i++, usleep(1000)) write(*p, 0, 0);
      close(*p);                                     // aspetta che sia uscito tutto
      delete p;
    }
    ports.clear();
  }

  static std::string listing(const char *dir)
  {
    std::string o;
    if (DIR *d = opendir(dir))
    {
      while (dirent *e = readdir(d))
        if (e->d_name[0] != '.') o += std::string(o.empty() ? "" : " ") + e->d_name;
      closedir(d);
    }
    return o.empty() ? "none" : o;
  }
  static std::string text(const std::string &path)
  {
    char b[200] = "";
    if (FILE *f = fopen(path.c_str(), "r")) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); }
    b[strcspn(b, "\r\n")] = 0;
    return b;
  }
  // Che cosa offre la macchina: serve a decidere MIDI dal computer, Link e MIDI via rete. Solo lettura
  std::string MidiPorts::describe()
  {
    std::string o = "device: USB to computer (udc): ";
    const std::string udc = listing("/sys/class/udc");
    o += udc;
    for (size_t i = 0; udc != "none" && i < udc.size();)
    {
      const size_t k = std::min(udc.find(' ', i), udc.size());
      const std::string n = udc.substr(i, k - i);
      o += " [" + n + ": " + text("/sys/class/udc/" + n + "/state") + ", " + text("/sys/class/udc/" + n + "/function") + "]";
      i = k + 1;
    }
    o += "; gadget " + listing("/sys/kernel/config/usb_gadget") + "; network:";
    ifaddrs *a = 0;
    if (!getifaddrs(&a))
      for (ifaddrs *i = a; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_PACKET)
        {
          bool ip = false;
          for (ifaddrs *k = a; k; k = k->ifa_next)
            ip |= k->ifa_addr && k->ifa_addr->sa_family == AF_INET && !strcmp(k->ifa_name, i->ifa_name);
          o += std::string(" ") + i->ifa_name + (i->ifa_flags & IFF_UP ? " up" : " down") + (i->ifa_flags & IFF_RUNNING ? " connected" : "") + (i->ifa_flags & IFF_MULTICAST ? " multicast" : "") + (ip ? " with address" : "") + ",";
        }
    if (a) freeifaddrs(a);
    return o;
  }
}
#else
namespace emu { void MidiPorts::keyboard(const uint8_t *, int) {} void MidiPorts::start() {} void MidiPorts::stop() {} std::string MidiPorts::describe() { return ""; } }
#endif
