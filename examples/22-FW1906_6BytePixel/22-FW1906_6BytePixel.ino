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
// Example 22: 6-byte Addressable Pixel (FW1906-style)    //
//                                                        //
////////////////////////////////////////////////////////////

// The Pixel class supports 3 to 8 bytes per pixel.  For a 6-byte RGB+CCT
// driver such as the FW1906, pass a six-character pixelType describing the
// transmitted byte order.  This sketch uses "GRBCWX":
//
//   G = green, R = red, B = blue, C = cool white, W = warm white,
//   X = padding byte (transmitted as 0x00)
//
// Adjust the character order to match your strip if colors do not line up.
// If your pixel IC needs different timing, tune it with pixel.setTiming().

#define PIXEL_PIN       23
#define NPIXELS         10
#define WARM_LED_TEMP   2700    // Kelvin, warm-white LED temperature
#define COOL_LED_TEMP   6500    // Kelvin, cool-white LED temperature

#include "DomusKit.h"

Pixel pixel(PIXEL_PIN,"GRBCWX");        // 6-byte pixel: G, R, B, C, W, pad
Pixel::Color colorRGB;
Pixel::Color colorWC;

///////////////////////////////

struct DEV_PixelRGB : Service::LightBulb {

  Characteristic::On power{0,true};
  Characteristic::Hue H{0,true};
  Characteristic::Saturation S{0,true};
  Characteristic::Brightness V{100,true};

  DEV_PixelRGB() : Service::LightBulb(){
    V.setRange(5,100,1);
    update();
  }

  boolean update() override {
    colorRGB=Pixel::HSV(H.getNewVal(),S.getNewVal(),V.getNewVal()*power.getNewVal(),0,0);
    pixel.set(colorRGB+colorWC,NPIXELS);
    return(true);
  }
};

///////////////////////////////

struct DEV_PixelCCT : Service::LightBulb {

  Characteristic::On power{0,true};
  Characteristic::Brightness V{100,true};
  Characteristic::ColorTemperature T{(uint32_t)(1.0e6/((COOL_LED_TEMP+WARM_LED_TEMP)/2.0)),true};

  DEV_PixelCCT() : Service::LightBulb(){
    V.setRange(5,100,1);
    T.setRange(1.0e6/COOL_LED_TEMP,1.0e6/WARM_LED_TEMP);
    update();
  }

  boolean update() override {
    colorWC=pixel.CCT(1.0e6/T.getNewVal(),V.getNewVal()*power.getNewVal());
    pixel.set(colorRGB+colorWC,NPIXELS);
    return(true);
  }
};

///////////////////////////////

void setup(){
  Serial.begin(115200);

  pixel.setTemperatures(WARM_LED_TEMP,COOL_LED_TEMP);

  domusKit.begin(Category::Lighting,"DomusKit FW1906");

  SPAN_ACCESSORY("FW1906 Bridge");

  SPAN_ACCESSORY("FW1906 RGB");
    new DEV_PixelRGB();

  SPAN_ACCESSORY("FW1906 CCT");
    new DEV_PixelCCT();
}

void loop(){
  domusKit.poll();
}
