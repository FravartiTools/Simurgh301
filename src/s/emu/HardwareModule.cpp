#include "HardwareModule.h"
#include <dlfcn.h>
#include <elf.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <hal/log.h>

namespace
{
  struct Module
  {
    uint8_t *base = 0;
    size_t size = 0;
    std::unordered_map<std::string, uintptr_t> symbols;
    std::vector<std::pair<uintptr_t, size_t>> fini;
  };
  std::vector<Module *> modules;
  std::string lastError;

  bool readFile(const char *path, std::vector<uint8_t> &d)
  {
    FILE *f = fopen(path, "rb");
    if (!f)
      return false;
    uint8_t b[65536];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0)
      d.insert(d.end(), b, b + n);
    fclose(f);
    return true;
  }

  bool headerOk(const uint8_t *d, size_t n)
  {
    if (n < sizeof(Elf32_Ehdr))
      return false;
    const Elf32_Ehdr *h = (const Elf32_Ehdr *)d;
    return !memcmp(h->e_ident, ELFMAG, SELFMAG) && h->e_ident[EI_CLASS] == ELFCLASS32 &&
           h->e_ident[EI_DATA] == ELFDATA2LSB && h->e_type == ET_REL && h->e_machine == EM_ARM;
  }

  // ---- le poche funzioni della libreria C del firmware (newlib) che su Linux hanno un altro nome
  struct Reent // inizio di struct _reent: serve solo a stdin/stdout/stderr
  {
    int err;
    FILE *in, *out, *errout;
    char rest[1024];
  };
  Reent *getReent()
  {
    static __thread Reent r;
    r.in = stdin, r.out = stdout, r.errout = stderr;
    return &r;
  }
  void assertFunc(const char *file, int line, const char *func, const char *what)
  {
    logError("assert in %s:%d %s: %s", file ? file : "?", line, func ? func : "?", what ? what : "?");
    abort();
  }
  int *newlibErrno() { return &getReent()->err; }
  char dsoHandle;

  uintptr_t resolve(const char *name)
  {
    if (!strcmp(name, "__getreent"))
      return (uintptr_t)&getReent;
    if (!strcmp(name, "__assert_func"))
      return (uintptr_t)&assertFunc;
    if (!strcmp(name, "__errno"))
      return (uintptr_t)&newlibErrno;
    if (!strcmp(name, "__dso_handle"))
      return (uintptr_t)&dsoHandle;
    dlerror();
    if (void *p = dlsym(RTLD_DEFAULT, name))
      return (uintptr_t)p;
    // Nel compilatore dell'ER-301 size_t e int32_t sono "long", qui "int": stessa forma in memoria
    // (32 bit), nome C++ diverso. Si riprova traducendo i tipi, senza toccare i nomi veri e propri.
    if (strncmp(name, "_Z", 2))
      return 0;
    for (int kind = 1; kind < 4; kind++)
    {
      std::string s = name;
      bool changed = false;
      for (size_t i = 2; i < s.size(); i++)
      {
        if (s[i] >= '0' && s[i] <= '9' && s[i - 1] != 'S' && s[i - 1] != 'T')
        {
          size_t n = 0;
          for (; i < s.size() && s[i] >= '0' && s[i] <= '9' && n < s.size(); i++)
            n = n * 10 + (s[i] - '0');
          i += n - 1; // salta l'identificatore
          continue;
        }
        if ((kind & 1) && s[i] == 'm')
          s[i] = 'j', changed = true;
        else if ((kind & 2) && s[i] == 'l')
          s[i] = 'i', changed = true;
      }
      if (changed)
        if (void *p = dlsym(RTLD_DEFAULT, s.c_str()))
        {
          logInfo("HardwareModule: %s -> %s", name, s.c_str());
          return (uintptr_t)p;
        }
    }
    return 0;
  }

  Module *fail(Module *m, const std::string &why)
  {
    lastError = why;
    logError("HardwareModule: %s", why.c_str());
    if (m)
    {
      if (m->base)
        munmap(m->base, m->size);
      delete m;
    }
    return 0;
  }

  Module *load(const char *path)
  {
    std::vector<uint8_t> f;
    if (!readFile(path, f) || !headerOk(f.data(), f.size()))
      return fail(0, std::string(path) + ": not an ER-301 module");
    const std::string who = std::string(path).substr(std::string(path).rfind('/') + 1);
    const Elf32_Ehdr *eh = (const Elf32_Ehdr *)f.data();
    const size_t ns = eh->e_shnum;
    if (eh->e_shentsize != sizeof(Elf32_Shdr) || eh->e_shoff > f.size() || ns * sizeof(Elf32_Shdr) > f.size() - eh->e_shoff)
      return fail(0, who + ": truncated");
    const Elf32_Shdr *sh = (const Elf32_Shdr *)(f.data() + eh->e_shoff);
    const Elf32_Shdr *symtab = 0;
    for (size_t i = 0; i < ns; i++)
    {
      if (sh[i].sh_type != SHT_NOBITS && (sh[i].sh_offset > f.size() || sh[i].sh_size > f.size() - sh[i].sh_offset))
        return fail(0, who + ": truncated");
      if (sh[i].sh_type == SHT_SYMTAB)
        symtab = &sh[i];
    }
    if (!symtab || symtab->sh_link >= ns)
      return fail(0, who + ": no symbols");

    // Spazio: sezioni + simboli COMMON + un "trampolino" per ogni simbolo esterno
    const Elf32_Sym *sy = (const Elf32_Sym *)(f.data() + symtab->sh_offset);
    const size_t nsym = symtab->sh_size / sizeof(Elf32_Sym);
    const char *str = (const char *)f.data() + sh[symtab->sh_link].sh_offset;
    const size_t strn = sh[symtab->sh_link].sh_size;
    if (!strn || str[strn - 1])
      return fail(0, who + ": bad names");
    size_t size = 0;
    auto place = [&size](size_t n, size_t align) {
      if (align < 1)
        align = 1;
      size = (size + align - 1) / align * align;
      size_t at = size;
      size += n;
      return at;
    };
    std::vector<size_t> at(ns, (size_t)-1), common(nsym, 0);
    for (size_t i = 0; i < ns; i++)
      if ((sh[i].sh_flags & SHF_ALLOC) && sh[i].sh_type != SHT_ARM_EXIDX)
        at[i] = place(sh[i].sh_size, sh[i].sh_addralign);
    for (size_t i = 1; i < nsym; i++)
      if (sy[i].st_shndx == SHN_COMMON)
        common[i] = place(sy[i].st_size, sy[i].st_value);
    const size_t veneers = place(nsym * 8, 8);

    Module *m = new Module;
    m->size = (size + 4095) / 4096 * 4096;
    void *mem = mmap(0, m->size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
      return fail(m, who + ": out of memory");
    m->base = (uint8_t *)mem;
    for (size_t i = 0; i < ns; i++)
      if (at[i] != (size_t)-1 && sh[i].sh_type != SHT_NOBITS)
        memcpy(m->base + at[i], f.data() + sh[i].sh_offset, sh[i].sh_size);

    // Simboli
    std::vector<uintptr_t> value(nsym, 0);
    std::string missing;
    for (size_t i = 1; i < nsym; i++)
    {
      const Elf32_Sym &s = sy[i];
      if (s.st_name >= strn)
        return fail(m, who + ": bad names");
      const char *name = str + s.st_name;
      if (s.st_shndx == SHN_UNDEF)
      {
        value[i] = resolve(name);
        if (!value[i] && ELF32_ST_BIND(s.st_info) != STB_WEAK)
          missing += std::string(missing.empty() ? "" : ", ") + name;
        uint32_t *v = (uint32_t *)(m->base + veneers + i * 8);
        v[0] = 0xe51ff004; // ldr pc, [pc, #-4]
        v[1] = value[i];
      }
      else if (s.st_shndx == SHN_ABS)
        value[i] = s.st_value;
      else if (s.st_shndx == SHN_COMMON)
        value[i] = (uintptr_t)m->base + common[i];
      else if (s.st_shndx < ns && at[s.st_shndx] != (size_t)-1)
        value[i] = (uintptr_t)m->base + at[s.st_shndx] + s.st_value;
      if (s.st_shndx != SHN_UNDEF && ELF32_ST_BIND(s.st_info) != STB_LOCAL && ELF32_ST_TYPE(s.st_info) == STT_FUNC)
        m->symbols[name] = value[i];
    }
    if (!missing.empty())
      return fail(m, who + " needs functions this version does not have: " + missing);

    // Rilocazioni
    for (size_t r = 0; r < ns; r++)
    {
      if (sh[r].sh_type != SHT_REL || sh[r].sh_info >= ns || at[sh[r].sh_info] == (size_t)-1)
        continue;
      const Elf32_Shdr &target = sh[sh[r].sh_info];
      const bool code = target.sh_flags & SHF_EXECINSTR;
      const Elf32_Rel *rel = (const Elf32_Rel *)(f.data() + sh[r].sh_offset);
      for (size_t k = 0; k < sh[r].sh_size / sizeof(Elf32_Rel); k++)
      {
        const uint32_t type = ELF32_R_TYPE(rel[k].r_info), si = ELF32_R_SYM(rel[k].r_info);
        if (type == R_ARM_NONE || type == R_ARM_V4BX) // "bx" esiste su ARMv7: resta com'e'
          continue;
        if (si >= nsym || rel[k].r_offset + 4 > target.sh_size)
          return fail(m, who + ": bad relocation");
        const uintptr_t loc = (uintptr_t)m->base + at[sh[r].sh_info] + rel[k].r_offset;
        uint32_t w;
        memcpy(&w, (void *)loc, 4);
        const uintptr_t S = value[si];
        switch (type)
        {
        case R_ARM_ABS32:
        case R_ARM_TARGET1:
          w += S;
          break;
        case R_ARM_REL32:
          w += S - loc;
          break;
        case R_ARM_PREL31: // solo tabelle per le eccezioni
          w = (w & 0x80000000u) | (((((int32_t)(w << 1)) >> 1) + S - loc) & 0x7fffffffu);
          break;
        case R_ARM_PC24:
        case R_ARM_PLT32:
        case R_ARM_CALL:
        case R_ARM_JUMP24:
        {
          uintptr_t to = S;
          if (sy[si].st_shndx == SHN_UNDEF)
          {
            if (!S) // funzione debole assente: la chiamata diventa un nop
            {
              w = (w & 0xf0000000u) | 0x0320f000u;
              break;
            }
            to = (uintptr_t)m->base + veneers + si * 8;
          }
          const int32_t off = (((int32_t)(w << 8)) >> 6) + (int32_t)(to - loc);
          if ((off & 3) || off < -0x02000000 || off >= 0x02000000)
            return fail(m, who + ": unsupported call");
          w = (w & 0xff000000u) | ((off >> 2) & 0x00ffffffu);
          break;
        }
        case R_ARM_MOVW_ABS_NC:
        case R_ARM_MOVT_ABS:
        {
          uint32_t v = (uint32_t)(int32_t)(int16_t)(((w & 0xf0000) >> 4) | (w & 0xfff)) + S;
          if (type == R_ARM_MOVT_ABS)
            v >>= 16;
          w = (w & 0xfff0f000u) | ((v & 0xf000) << 4) | (v & 0xfff);
          break;
        }
        default:
          return fail(m, who + ": unknown relocation " + std::to_string(type));
        }
        memcpy((void *)loc, &w, 4);
        (void)code;
      }
    }
    __builtin___clear_cache((char *)m->base, (char *)m->base + m->size);
    logInfo("HardwareModule: %s loaded at %p, %u KB", who.c_str(), m->base, (unsigned)(m->size / 1024));

    // Costruttori statici
    typedef void (*Fn)();
    for (size_t i = 0; i < ns; i++)
    {
      if (at[i] == (size_t)-1)
        continue;
      if (sh[i].sh_type == SHT_INIT_ARRAY || sh[i].sh_type == SHT_PREINIT_ARRAY)
        for (size_t k = 0; k < sh[i].sh_size / 4; k++)
          if (Fn fn = ((Fn *)(m->base + at[i]))[k])
            fn();
      if (sh[i].sh_type == SHT_FINI_ARRAY)
        m->fini.push_back(std::make_pair((uintptr_t)m->base + at[i], (size_t)sh[i].sh_size / 4));
    }
    return m;
  }
}

extern "C" int hwmod_is(const char *path)
{
  uint8_t b[sizeof(Elf32_Ehdr)];
  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;
  size_t n = fread(b, 1, sizeof b, f);
  fclose(f);
  return headerOk(b, n);
}

extern "C" void *hwmod_open(const char *path)
{
#if defined(__arm__) && defined(__ARM_PCS_VFP)
  Module *m = load(path);
  if (m)
    modules.push_back(m);
  return m;
#else
  return fail(0, "ER-301 modules need an ARM processor");
#endif
}

extern "C" int hwmod_owns(void *handle)
{
  for (Module *m : modules)
    if (m == handle)
      return 1;
  return 0;
}

extern "C" void *hwmod_sym(void *handle, const char *name)
{
  Module *m = (Module *)handle;
  auto i = m->symbols.find(name);
  if (i != m->symbols.end())
    return (void *)i->second;
  lastError = std::string("symbol not found: ") + name;
  return 0;
}

// La memoria resta: oggetti e tipi SWIG del pacchetto possono essere ancora in uso.
extern "C" void hwmod_close(void *) {}
extern "C" const char *hwmod_error(void) { return lastError.c_str(); }
