return {

  -- Sulla MPC uno scatto della jog vale 7 unita' (Live::UnitsPerDetent): uno scatto = una riga.
  EncoderThreshold = {Default = 7, SlidingList = 7, DurationControl = 7},

  EncoderSensitivity = {Default = 1.0, SampleDisplay = 0.01},

  Zoom = {In = 2, Out = 2},

  DetailPanel = {
    X = math.floor(0.5 * (app.BUTTON4_CENTER + app.BUTTON5_CENTER)) + 3
  }
}
