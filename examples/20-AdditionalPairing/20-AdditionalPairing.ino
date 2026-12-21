/*********************************************************************************
 *  MIT License
 *
 *  Copyright (c) 2026 Rattapon A.
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in all
 *  copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *  SOFTWARE.
 *
 ********************************************************************************/

////////////////////////////////////////////////////////////
//                                                        //
//    DomusKit: A HomeKit implementation for the ESP32    //
//                                                        //
// Example 20: Additional Pairing (Multi-Admin) window    //
//                                                        //
////////////////////////////////////////////////////////////

// Once a DomusKit accessory is paired, new Pair-Setup requests are rejected.
// The optional additional pairing window lets you add another Admin Controller
// without erasing the existing pairing.  DomusKit updates the MDNS status flag
// ("sf") while the window is open so controllers know pairing is available.
//
// Use these Serial Monitor commands:
//   @p       open the additional Pairing window for 120 seconds
//   @p 300   open it for 300 seconds
//   @c       close the window immediately
//   @q       show whether the window is open
//
// With closeOnPair=true the window closes automatically after the next
// successful pairing.

#include "DomusKit.h"

void openPairingWindow(const char *cmd){
  const char *arg=cmd+1;                                  // skip the '@p' command letter
  uint32_t timeoutSec=(arg && *arg)?(uint32_t)strtoul(arg,NULL,10):120;
  domusKit.setAdditionalPairing(true,timeoutSec,true);
  LOG0("\n*** Additional Pairing window opened for %lu seconds.\n\n",(unsigned long)timeoutSec);
}

void closePairingWindow(const char *){
  domusKit.setAdditionalPairing(false);
  LOG0("\n*** Additional Pairing window closed.\n\n");
}

void showPairingWindow(const char *){
  LOG0("\nAdditional Pairing window is %s.\n\n",domusKit.getAdditionalPairing()?"OPEN":"CLOSED");
}

void setup(){
  Serial.begin(115200);
  domusKit.setLogLevel(1);

  domusKit.begin(Category::Lighting,"DomusKit Pairing");

  new SpanUserCommand('p'," [seconds] - open additional Pairing window (default 120)",openPairingWindow);
  new SpanUserCommand('c'," - close additional Pairing window",closePairingWindow);
  new SpanUserCommand('q'," - show additional Pairing window state",showPairingWindow);

  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Identify();
      new Characteristic::Name("Pairing Light");
    new Service::LightBulb();
      new Characteristic::On();
}

void loop(){
  domusKit.poll();
}
