#pragma once

#include <hal/concurrency/Thread.h>
#include <string>

namespace od
{

  class Busy : public Thread
  {
  public:
    Busy();
    virtual ~Busy();

    void enable();
    void disable();
    void setText(const std::string &text);

  private:
    const uint32_t onEnable = EventFlags::flag01;
    const uint32_t onDisable = EventFlags::flag02;
    volatile bool mEnabled = false;
    virtual void run();
  };

} /* namespace od */
