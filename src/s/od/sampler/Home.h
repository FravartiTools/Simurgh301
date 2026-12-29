// Un file che non e' piu' al suo posto: la cartella dell'app ha cambiato nome o disco, ma cio' che stava in home/front c'e' ancora
#pragma once
#include <string>
namespace smp
{
  extern std::string home;                           // .../home/front, senza barra in fondo; vuota = non si cerca
  std::string found(const std::string &path);        // il percorso di prima se il file c'e' o se non si trova altrove
}
