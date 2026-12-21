/*********************************************************************************
 *  MIT License
 *  
 *  Copyright (c) 2020-2026 Gregg E. Berman
 *  
 *  https://github.com/HomeSpan/HomeSpan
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

#pragma once

//////////////////////////////////////////////////////
//      OPT-OUT COMPILE-TIME FEATURE FLAGS          //
//  Defaults (all 1/2) preserve full v0.1.0 behavior //

#ifndef DK_ENABLE_WEBLOG
  #define DK_ENABLE_WEBLOG 1
#endif
#ifndef DK_ENABLE_OTA
  #define DK_ENABLE_OTA 1
#endif
#ifndef DK_ENABLE_ETHERNET
  #define DK_ENABLE_ETHERNET 1
#endif
#ifndef DK_ENABLE_SPANPOINT
  #define DK_ENABLE_SPANPOINT 1
#endif
#ifndef DK_ENABLE_CAPTIVE_DNS
  #define DK_ENABLE_CAPTIVE_DNS 1
#endif
#ifndef DK_LOG_MAX_LEVEL
  #define DK_LOG_MAX_LEVEL 2
#endif

//////////////////////////////////////////////////////
//                DEFAULT SETTINGS                  //  

#define     DEFAULT_CATEGORY          Category::Lighting  // change with optional first argument in domusKit.begin()
#define     DEFAULT_DISPLAY_NAME      "DomusKit Server"   // change with optional second argument in domusKit.begin()
#define     DEFAULT_HOST_NAME         "DomusKit"          // change with optional third argument in domusKit.begin()
#define     DEFAULT_MODEL_NAME        "DomusKit-ESP32"    // change with optional fourth argument in domusKit.begin()

#define     DEFAULT_SETUP_CODE        "46637726"          // changed during network setup or with 'S' command

#define     DEFAULT_QR_ID             "DKIT"              // change with domusKit.setQRID(qrID);

#define     DEFAULT_AP_SSID           "DomusKit-Setup"    // change with domusKit.setApSSID(ssid)
#define     DEFAULT_AP_PASSWORD       "domuskit"          // change with domusKit.setApPassword(pwd)
#define     DEFAULT_OTA_PASSWORD      "domuskit-ota"      // change with 'O' command

#define     DEFAULT_AP_TIMEOUT        300                 // change with domusKit.setApTimeout(nSeconds)
#define     DEFAULT_COMMAND_TIMEOUT   120                 // change with domusKit.setCommandTimeout(nSeconds)

#define     DEFAULT_LOG_LEVEL         0                   // change with domusKit.setLogLevel(level)

#define     DEFAULT_TCP_PORT          80                  // change with domusKit.setPort(port);

#define     DEFAULT_WEBLOG_URL        "status"            // change with optional fourth argument in domusKit.enableWebLog()

#define     DEFAULT_FAVICON           ""

#define     DEFAULT_LOW_MEM_THRESHOLD     20000           // default low watermark memory (for internal RAM) threshold that triggers warning

#define     DEFAULT_REBOOT_CALLBACK_TIME  5000            // default time (in milliseconds) to check for reboot callback

#define     DEFAULT_CB_COMMAND_TIME       3000            // default time (in milliseconds) for Control Button to trigger Command Mode enter/exit
#define     DEFAULT_CB_RESET_TIME         10000           // default time (in milliseconds) for Control Button to trigger Factory Reset

/////////////////////////////////////////////////////
//              OTA PARTITION INFO                 //

#define     DOMUSKIT_MAGIC_COOKIE     "DomusKitMagicCookie##2026"

/////////////////////////////////////////////////////
//      Message Log Level Control Macros           //
//       0=Minimal, 1=Informative, 2=All           //

#if DK_LOG_MAX_LEVEL >= 0
  #define LOG0(format,...) do{ if(domusKit.getLogLevel()>=0)Serial.print ##__VA_OPT__(f)(format __VA_OPT__(,) __VA_ARGS__); }while(0)
#else
  #define LOG0(format,...) do{}while(0)
#endif
#if DK_LOG_MAX_LEVEL >= 1
  #define LOG1(format,...) do{ if(domusKit.getLogLevel()>=1)Serial.print ##__VA_OPT__(f)(format __VA_OPT__(,) __VA_ARGS__); }while(0)
#else
  #define LOG1(format,...) do{}while(0)
#endif
#if DK_LOG_MAX_LEVEL >= 2
  #define LOG2(format,...) do{ if(domusKit.getLogLevel()>=2)Serial.print ##__VA_OPT__(f)(format __VA_OPT__(,) __VA_ARGS__); }while(0)
#else
  #define LOG2(format,...) do{}while(0)
#endif

#if DK_ENABLE_WEBLOG
  #define WEBLOG(format,...) domusKit.addWebLog(false, format __VA_OPT__(,) __VA_ARGS__);
#else
  #define WEBLOG(format,...) do{}while(0)
#endif
   
//////////////////////////////////////////////////////
//   Types of Accessory Categories                  //
//   Reference: HAP Section 13                      //

enum class Category {
  Other=1,
  Bridges=2,
  Fans=3,
  GarageDoorOpeners=4,
  Lighting=5,
  Locks=6,
  Outlets=7,
  Switches=8,
  Thermostats=9,
  Sensors=10,
  SecuritySystems=11,
  Doors=12,
  Windows=13,
  WindowCoverings=14,
  ProgrammableSwitches=15,
  IPCameras=17,
  VideoDoorbells=18,
  AirPurifiers=19,
  Heaters=20,
  AirConditioners=21,
  Humidifiers=22,
  Dehumidifiers=23,
  Sprinklers=28,
  Faucets=29,
  ShowerSystems=30,
  Television=31
};
