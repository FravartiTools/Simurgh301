#include <od/sampler/Home.h>
#include <unistd.h>
namespace smp
{
  std::string home;
  std::string found(const std::string &p)
  {
    if (home.empty() || p.empty() || p[0] != '/' || access(p.c_str(), F_OK) == 0) return p;
    static const std::string mark = "/home/front/";
    const size_t k = p.rfind(mark);
    if (k == std::string::npos) return p;
    const std::string q = home + p.substr(k + mark.size() - 1);
    return access(q.c_str(), F_OK) == 0 ? q : p;
  }
}
