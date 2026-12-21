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
// Example 21: WebLog with custom CSS and JSON access     //
//                                                        //
////////////////////////////////////////////////////////////

// This sketch enables the built-in Web Log with a custom style sheet and
// shows how to consume its JSON endpoint.
//
// After the device connects to WiFi (type 's' in the Serial Monitor to see
// the full URL), open:
//
//   HTML: http://DomusKit-<DEVICE-ID>.local/status
//   JSON: http://DomusKit-<DEVICE-ID>.local/status?format=json
//
// You can also type '@j' in the Serial Monitor to stream the same JSON text
// to the Serial Monitor using domusKit.getWebLogJSON().

#include "DomusKit.h"

struct DEV_LED : Service::LightBulb {

  int ledPin;
  SpanCharacteristic *power;

  DEV_LED(int ledPin) : Service::LightBulb(){
    power=new Characteristic::On();
    this->ledPin=ledPin;
    pinMode(ledPin,OUTPUT);
    WEBLOG("LED on pin %d configured",ledPin);
  }

  boolean update() override {
    digitalWrite(ledPin,power->getNewVal());
    WEBLOG("LED on pin %d: %s",ledPin,power->getNewVal()?"ON":"OFF");
    return(true);
  }
};

void printJSONChunk(const char *chunk, void *){
  if(chunk)
    Serial.print(chunk);
  else
    Serial.println();
}

void dumpWebLogJSON(const char *){
  domusKit.getWebLogJSON(printJSONChunk,NULL);
}

void setup(){
  Serial.begin(115200);

  // Save 20 log entries, sync time from an NTP server, and serve the log at
  // /status (HTML) and /status?format=json (JSON).
  domusKit.enableWebLog(20,"pool.ntp.org","UTC","status");

  // Inline custom CSS.  For a strict Content Security Policy, reference an
  // external stylesheet instead with:
  //   domusKit.setWebLogCSS("https://example.com/domuskit.css",true);
  domusKit.setWebLogCSS(
    ".body {background-color:lightyellow;}"
    ".body h2 {color:blue;}"
    ".infoTable {background-color:lightgreen;}"
    ".logTable {background-color:lightblue;}"
  );

  domusKit.setLogLevel(1);
  domusKit.begin(Category::Lighting,"DomusKit WebLog JSON");

  new SpanUserCommand('j'," - stream full Web Log JSON to Serial Monitor",dumpWebLogJSON);

  SPAN_ACCESSORY("JSON Light");
    new DEV_LED(16);
}

void loop(){
  domusKit.poll();
}
