#pragma once

#include <stdint.h>

#include <od/ui/DialMap.h>
#include <od/ui/EncoderHysteresis.h>

namespace od
{

  class DialState
  {
  public:
    DialState();
    virtual ~DialState();

    void setMap(DialMap *map);
    DialMap *getMap()
    {
      return mpMap;
    }
    float getValue();
    float encoder(int change, bool shifted, bool fine);
    float zero();
    void save();
    float restore();
    void setWithValue(float value);

#ifndef SWIGLUA
    // Unita' di encoder per ogni scatto fisico. 0 = comportamento originale del modulo.
    // Con un valore positivo: uno scatto = un passo, piu' passi girando veloce, SHIFT = fine.
    static int sUnitsPerDetent;
#endif

  private:
    EncoderHysteresis mEncoderHysteresis;
    DialMap *mpMap = 0;

    // Using mixed radix system with 3 digits.
    DialPosition mPosition;
    DialPosition mSavedPosition;
    float mValue = 0.0f;
    bool mSaved = false;

    float set(const DialPosition &dp);
    int detents(int change, bool precise);
    int mRemainder = 0;
    uint32_t mLastMicros = 0;
  };

} /* namespace od */
