#pragma once

#include <od/graphics/GraphicContext.h>
#include <od/ui/JobQueue.h>
#include <string>

namespace od
{

  class UIThread
  {
  public:
    static void init();

    static void updateDisplay(void);

    // [mpc] Durante "Busy" l'albero grafico appartiene al thread di Lua: qui si
    // tiene fermo l'ultimo fotogramma e ci si disegna sopra il solo messaggio.
    static void beginBusyDisplay();
    static void setBusyText(const std::string &text);
    static void updateBusyDisplay();
    static bool saveScreenShotTo(const char *filename);
    static void restartScreenSaverTimer();
    static void setScreenSaverTime(int secs);
    static void activateScreenSaver();
    static void deactivateScreenSaver();
    static void setCycleMode(bool enabled);
    static void setOutputScale(float scale);
    static void setScreenSaver(const char *name);

    static void setMainGraphicContext(GraphicContext *context);
    static void setSubGraphicContext(GraphicContext *context);
    static void setMainOverlay(Graphic *graphic);
    static void setSubOverlay(Graphic *graphic);

    static void startEventTimer();
    static void stopEventTimer();

    static JobQueue *getRealtimeJobQueue();

  private:
    UIThread();
  };

} // namespace od