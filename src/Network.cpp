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

#include "version.h" 
 
#include <DNSServer.h>

#include "Network_HS.h"
#include "DomusKit.h"
#include "Utils.h"

using namespace Utils;

///////////////////////////////
// Bounded HTTP request reader for captive-portal configuration

static boolean parseContentLengthHeader(const char *header, int maxLen, int &contentLength){

  contentLength=0;

  const char *p=strcasestr(header,"Content-Length:");
  if(!p)
    return true;

  p+=15;
  while(*p==' ' || *p=='\t')
    p++;

  unsigned long val=0;
  const char *start=p;
  while(isdigit((unsigned char)*p)){
    val=val*10+(unsigned long)(*p-'0');
    if(val>(unsigned long)maxLen)
      return false;
    p++;
  }
  if(p==start)
    return false;
  if(*p!='\0' && *p!='\r' && *p!='\n' && *p!=' ' && *p!='\t')
    return false;

  contentLength=(int)val;
  return true;
}

///////////////////////////////

static int readHttpRequest(NetworkClient &client, uint8_t *buf, size_t maxLen, int &cLen, char *&headerEnd, uint32_t timeoutMs=500){

  unsigned long start=millis();
  size_t total=0;
  boolean headerParsed=false;
  size_t expectedLen=0;
  cLen=0;
  headerEnd=NULL;

  while(true){
    while(client.available()>0){
      if(total>=maxLen){
        LOG0("\n*** ERROR:  HTTP message exceeds maximum allowed (%d)\n\n",(int)maxLen);
        return(-1);
      }
      size_t want=maxLen-total;
      int avail=client.available();
      if((size_t)avail<want)
        want=(size_t)avail;
      int n=client.read(buf+total,want);
      if(n<=0)
        break;
      total+=(size_t)n;
    }

    buf[total]='\0';

    if(!headerParsed){
      char *p=strstr((char *)buf,"\r\n\r\n");
      if(p){
        *p='\0';
        headerEnd=p;
        size_t headerLen=(size_t)(p-(char *)buf);
        if(!parseContentLengthHeader((char *)buf,(int)maxLen,cLen) ||
           headerLen+4+(size_t)cLen>maxLen){
          LOG0("\n*** ERROR:  Malformed HTTP request (invalid Content-Length)\n\n");
          return(-1);
        }
        expectedLen=headerLen+4+(size_t)cLen;
        headerParsed=true;
      }
    }

    if(headerParsed && total>=expectedLen)
      return((int)total);

    if(total>=maxLen){
      LOG0("\n*** ERROR:  HTTP message exceeds maximum allowed (%d)\n\n",(int)maxLen);
      return(-1);
    }

    if((int32_t)(millis()-start)>=(int32_t)timeoutMs){
      LOG0("\n*** ERROR:  Timed out reading HTTP request\n\n");
      return(-1);
    }

    if(!client.connected() && client.available()==0){
      LOG0("\n*** ERROR:  Connection closed before HTTP request complete\n\n");
      return(-1);
    }

    delay(1);
  }
}

///////////////////////////////

void Network_HS::scan(){

  WiFi.scanDelete();
  domusKit.setStatus(HS_WIFI_SCANNING);
  int n=WiFi.scanNetworks();

  if(ssidList){
    for(int j=0;j<numSSID;j++)
      free(ssidList[j]);
    free(ssidList);
  }
  ssidList=NULL;
  numSSID=0;

  if(n<=0)
    return;

  ssidList=(char **)hs_calloc(n,sizeof(char *));

  for(int i=0;i<n;i++){
    boolean found=false;
    for(int j=0;j<numSSID;j++){
      if(!strcmp(WiFi.SSID(i).c_str(),ssidList[j]))
        found=true;
    }
    if(!found){
      ssidList[numSSID]=(char *)hs_calloc(WiFi.SSID(i).length()+1,sizeof(char));
      sprintf(ssidList[numSSID],"%s",WiFi.SSID(i).c_str());
      numSSID++;
    }
  }

}

///////////////////////////////

void Network_HS::serialConfigure(){

  wifiData.ssid[0]='\0';
  wifiData.pwd[0]='\0';

  LOG0("*** WiFi Setup - Scanning for Networks...\n\n");
  
  scan();         // scan for networks    

  for(int i=0;i<numSSID;i++)
    LOG0("  %d) %s\n",i+1,ssidList[i]);
         
  while(!strlen(wifiData.ssid)){
    LOG0("\n>>> WiFi SSID: ");
    readSerial(wifiData.ssid,MAX_SSID);
    if(atoi(wifiData.ssid)>0 && atoi(wifiData.ssid)<=numSSID){
      strcpy(wifiData.ssid,ssidList[atoi(wifiData.ssid)-1]);
    }
    LOG0("%s\n",wifiData.ssid);
  }
  
  while(!strlen(wifiData.pwd)){
    LOG0(">>> WiFi PASS: ");
    readSerial(wifiData.pwd,MAX_PWD);    
    LOG0("%s\n",mask(wifiData.pwd,2).c_str());
  }

  return;
}

///////////////////////////////

boolean Network_HS::allowedCode(char *s){
  return(
    strcmp(s,"00000000") && strcmp(s,"11111111") && strcmp(s,"22222222") && strcmp(s,"33333333") && 
    strcmp(s,"44444444") && strcmp(s,"55555555") && strcmp(s,"66666666") && strcmp(s,"77777777") &&
    strcmp(s,"88888888") && strcmp(s,"99999999") && strcmp(s,"12345678") && strcmp(s,"87654321"));
}

///////////////////////////////

void Network_HS::apConfigure(){

  setupCode[0]='\0';

  LOG0("*** Starting Access Point: %s / %s\n",apSSID,apPassword);
          
  LOG0("\nScanning for Networks...\n\n");
  
  scan();                   // scan for networks    

  for(int i=0;i<numSSID;i++)
    LOG0("  %d) %s\n",i+1,ssidList[i]);

  domusKit.setStatus(HS_AP_STARTED);

  NetworkServer apServer(80);
  client=0;
    
  const byte DNS_PORT = 53;
  DNSServer dnsServer;
  IPAddress apIP(192, 168, 4, 1);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSSID,apPassword);             // start access point
  dnsServer.start(DNS_PORT, "*", apIP);       // start DNS server that resolves every request to the address of this device
  apServer.begin();

  alarmTimeOut=millis()+lifetime;            // Access Point will shut down when alarmTimeOut is reached
  apStatus=0;                                // status will be "timed out" unless changed

  LOG0("\nReady.\n");

  while(1){                                  // loop until we get timed out (which will be accelerated if save/cancel selected)

    if(domusKit.controlButton && domusKit.controlButton->triggered(9999,3000)){
      LOG0("\n*** Access Point Terminated.  Restarting...\n\n");
      domusKit.setStatus(HS_AP_TERMINATED);
      domusKit.controlButton->wait();
      domusKit.reboot();
    }

    if(millis()>alarmTimeOut){
      WiFi.softAPdisconnect(true);           // terminate connections and shut down captive access point
      delay(100);
      if(apStatus==1){
        LOG0("\n*** Access Point: Exiting and Saving Settings\n\n");
        return;
      } else {
        if(apStatus==0)
          LOG0("\n*** Access Point: Timed Out (%ld seconds).",lifetime/1000);
        else 
          LOG0("\n*** Access Point: Configuration Cancelled.");
        LOG0("  Restarting...\n\n");
        domusKit.setStatus(HS_AP_TERMINATED);
        domusKit.reboot();
      }
    }

    dnsServer.processNextRequest();

    if((client=apServer.accept())){                       // found a new HTTP client
      LOG2("=======================================\n");
      LOG1("** Access Point Client Connected: (");
      LOG1(millis()/1000);
      LOG1(" sec) ");
      LOG1(client.remoteIP());
      LOG1("\n");
      LOG2("\n");
      delay(50);                                        // pause to allow data buffer to begin to populate
    }
    
    if(client && client.available()){                   // if connection exists and data is available

      LOG2("<<<<<<<<< ");
      LOG2(client.remoteIP());
      LOG2(" <<<<<<<<<\n");

      TempBuffer<uint8_t> httpBuf(MAX_HTTP+1);          // leave room for null character added below
      int cLen=0;
      char *headerEnd=NULL;

      int nBytes=readHttpRequest(client,httpBuf,MAX_HTTP,cLen,headerEnd,500);

      if(nBytes<0){
        badRequestError();
        continue;
      }

      httpBuf[nBytes]='\0';                              // add null character to enable string functions

      char *body=(char *)httpBuf.get();                  // char pointer to start of HTTP Body

      if(!headerEnd){
        badRequestError();
        LOG0("\n*** ERROR:  Malformed HTTP request (can't find blank line indicating end of BODY)\n\n");
        continue;
      }

      uint8_t *content=(uint8_t *)headerEnd+4;           // byte pointer to start of optional HTTP Content

      if((size_t)nBytes!=strlen(body)+4+(size_t)cLen){
        badRequestError();
        LOG0("\n*** ERROR:  Malformed HTTP request (Content-Length plus Body Length does not equal total number of bytes read)\n\n");
        continue;
      }

      LOG2(body);
      LOG2("\n------------ END BODY! ------------\n");

      content[cLen]='\0';                               // add a trailing null on end of any contents, which should always be text-based

      processRequest(body, (char *)content);            // process request
      
      LOG2("\n");

    } // process Client

    domusKit.resetWatchdog();
  } // while 1

}

///////////////////////////////

void Network_HS::processRequest(char *body, char *formData){
  
  String responseHead="HTTP/1.1 200 OK\r\nContent-type: text/html; charset=utf-8\r\n\r\n";

  String messageHead= "<html>"
                        "<head>"
                          "<meta charset=\"utf-8\">"
                          "<title>DomusKit Setup</title>"
                          "<style>"
                            "p{font-size:300%; margin:1em}"
                            "label{font-size:300%; margin:1em}"
                            "input{font-size:250%; margin:1em}"
                            "button{font-size:250%; margin:1em}"
                            "body{background-color:lightyellow}"
                          "</style>";
  
  String messageBody= "<body><center><p><b>DomusKit Setup</b></p></center>";

  if(!strncmp(body,"POST /configure ",16) &&                              // POST CONFIGURE
     strstr(body,"Content-Type: application/x-www-form-urlencoded")){     // check that content is from a form

    LOG2(formData);                                                       // print form data
    LOG2("\n------------ END DATA! ------------\n");
               
    LOG1("In Post Configure...\n");

    getFormValue(formData,"network",wifiData.ssid,MAX_SSID);
    getFormValue(formData,"pwd",wifiData.pwd,MAX_PWD);

    domusKit.setStatus(HS_WIFI_CONNECTING);

    messageHead+= "<meta http-equiv = \"refresh\" content = \"" + String(domusKit.wifiTimeCounter/1000) + "; url = /wifi-status\" />";

    messageBody+= "<p>Initiating WiFi connection to:</p><p><b>" + escapeHTML(wifiData.ssid) + "</b></p>"
                  "<p>(waiting " + String((domusKit.wifiTimeCounter++)/1000) + " seconds to check for response)</p>";
                  
    WiFi.begin(wifiData.ssid,wifiData.pwd);              
  
  } else

  if(!strncmp(body,"POST /save ",11)){                                    // GET SAVE
    char codeBuf[32];
    int codeLen=getFormValue(formData,"code",codeBuf,sizeof(codeBuf)-1);
    boolean codeOK=true;

    setupCode[0]='\0';
    if(codeLen>0){
      codeOK=(codeLen==8);
      for(int i=0;i<codeLen && codeOK;i++){
        if(!isdigit((unsigned char)codeBuf[i]))
          codeOK=false;
      }
      if(codeOK && !allowedCode(codeBuf))
        codeOK=false;
      if(codeOK)
        strcpy(setupCode,codeBuf);
    }

    if(codeOK){
      messageBody+= "<p><b>Settings saved!</b></p><p>Restarting DomusKit.</p><p>Closing window...</p>";
      alarmTimeOut=millis()+2000;
      apStatus=1;
      
    } else {
    messageHead+= "<meta http-equiv = \"refresh\" content = \"4; url = /wifi-status\" />";
    messageBody+= "<p><b>Invalid or Disallowed Setup Code!</b></p><p>Returning to configuration page...</p>";
    }
    
  } else

  if(!strncmp(body,"GET /cancel ",12)){                                   // GET CANCEL
    messageBody+= "<p><b>Configuration Canceled!</b></p><p>Restarting DomusKit.</p><p>Closing window...</p>";
    alarmTimeOut=millis()+2000;
    apStatus=-1;
    
  } else

  if(!strncmp(body,"GET /wifi-status ",17)){                              // GET WIFI-STATUS

    LOG1("In Get WiFi Status...\n");

    if(WiFi.status()!=WL_CONNECTED){
      messageHead+= "<meta http-equiv = \"refresh\" content = \"" + String(domusKit.wifiTimeCounter/1000) + "; url = /wifi-status\" />";
      messageBody+= "<p>Re-initiating connection to:</p><p><b>" + escapeHTML(wifiData.ssid) + "</b></p>";
      messageBody+= "<p>(waiting " + String((domusKit.wifiTimeCounter++)/1000) + " seconds to check for response)</p>";
      messageBody+= "<p>Access Point termination in " + String((alarmTimeOut-millis())/1000) + " seconds.</p>";
      messageBody+= "<center><button onclick=\"document.location='/hotspot-detect.html'\">Cancel</button></center>";
      WiFi.begin(wifiData.ssid,wifiData.pwd);
      
    } else {

      domusKit.setStatus(HS_AP_CONNECTED);
          
      messageBody+= "<p>SUCCESS! Connected to:</p><p><b>" + escapeHTML(wifiData.ssid) + "</b></p>";
      messageBody+= "<p>You may enter new 8-digit Setup Code below, or leave blank to retain existing code.</p>";

      messageBody+= "<form action=\"/save\" method=\"post\">"
                      "<label for=\"code\">Setup Code:</label>"
                      "<center><input size=\"32\" type=\"tel\" id=\"code\" name=\"code\" placeholder=\"12345678\" pattern=\"[0-9]{8}\" maxlength=8></center>"
                      "<center><input style=\"font-size:300%\" type=\"submit\" value=\"SAVE Settings\"></center>"
                    "</form>";
                    
      messageBody+= "<center><button style=\"font-size:300%\" onclick=\"document.location='/cancel'\">CANCEL Configuration</button></center>";
    }
  
  } else                                                                

  if(!strncmp(body,"GET /domuskit-landing ",22)){
    LOG1("In Landing Page...\n");

    domusKit.setStatus(HS_AP_CONNECTED);
    domusKit.wifiTimeCounter.reset();

    messageBody+= "<p>Welcome to DomusKit! This page allows you to configure the above DomusKit device to connect to your WiFi network.</p>"
                  "<p>The LED on this device should be <em>double-blinking</em> during this configuration.</p>"
                  "<form action=\"/configure\" method=\"post\">"
                    "<label for=\"ssid\">WiFi Network:</label>"
                    "<center><input size=\"32\" list=\"network\" name=\"network\" placeholder=\"Choose or Type\" required maxlength=" + String(MAX_SSID) + "></center>"
                    "<datalist id=\"network\">";

    for(int i=0;i<numSSID;i++)
      messageBody+=   "<option value=\"" + escapeHTML(ssidList[i]) + "\">" + escapeHTML(ssidList[i]) + "</option>";
    
    messageBody+=   "</datalist><br><br>"
                    "<label for=\"pwd\">WiFi Password:</label>"
                    "<center><input size=\"32\" type=\"password\" id=\"pwd\" name=\"pwd\" required maxlength=" + String(MAX_PWD) + "></center>"
                    "<br><br>"
                    "<center><input style=\"font-size:300%\" type=\"submit\" value=\"SUBMIT\"></center>"
                  "</form>"
                  "<center><button style=\"font-size:300%\" onclick=\"document.location='/cancel'\">CANCEL Configuration</button></center>";                                    
  } else 
  
  if(!strstr(body,"wispr")){
    responseHead="HTTP/1.1 302 Found\r\nLocation: /domuskit-landing\r\n\r\n";
  }

  messageHead+= "</head>";            // close out head tag
  messageBody+= "</body></html>";     // close out body and html tags

  LOG2("\n>>>>>>>>>> ");
  LOG2(client.remoteIP());
  LOG2(" >>>>>>>>>>\n");
  LOG2(responseHead);
  LOG2(messageHead);
  LOG2(messageBody);
  LOG2("\n");
  client.print(responseHead);
  client.print(messageHead);
  client.print(messageBody);
  LOG2("------------ SENT! --------------\n");
    
} // processRequest

//////////////////////////////////////

int Network_HS::getFormValue(const char *formData, const char *tag, char *value, int maxSize){

  if(value && maxSize>=0)
    value[0]='\0';

  if(!formData || !tag || !value || maxSize<=0 || !*tag)
    return(-1);

  size_t tagLen=strlen(tag);
  const char *p=formData;

  while(p && *p){
    const char *eq=strchr(p,'=');

    if(eq && (size_t)(eq-p)==tagLen && !strncasecmp(p,tag,tagLen)){
      const char *v=eq+1;                         // point to beginning of value
      int len=0;                                  // track length of value

      while(*v!='\0' && *v!='&' && len<maxSize){  // copy the value until null, '&', or maxSize is reached
        if(*v=='%'){                              // this is an escaped character of form %XX
          if(isxdigit((unsigned char)v[1]) && isxdigit((unsigned char)v[2])){
            unsigned int hexVal=0;
            sscanf(v+1,"%2x",&hexVal);
            *value++=(char)hexVal;
            v+=3;
          } else {
            *value++='%';
            v++;
          }
        } else {
          *value++=(*v=='+'?' ':*v);              // HTML Forms use '+' for spaces (and '+' signs are escaped)
          v++;
        }
        len++;
      }

      *value='\0';                    // add terminating null
      return(len);
    }

    p=strchr(p,'&');                  // advance to start of next parameter
    if(p)
      p++;
  }

  return(-1);
  
}

//////////////////////////////////////

int Network_HS::badRequestError(){

  char s[]="HTTP/1.1 400 Bad Request\r\n\r\n";
  LOG2("\n>>>>>>>>>> ");
  LOG2(client.remoteIP());
  LOG2(" >>>>>>>>>>\n");
  LOG2(s);
  client.print(s);
  LOG2("------------ SENT! --------------\n");
  
  delay(1);
  client.stop();

  return(-1);
}

//////////////////////////////////////
  
HS_ExpCounter::HS_ExpCounter(uint32_t _minCount, uint32_t _maxCount, uint8_t _totalSteps){
  config(_minCount,_maxCount,_totalSteps);
}

void HS_ExpCounter::config(uint32_t _minCount, uint32_t _maxCount, uint8_t _totalSteps){  
  if(_minCount==0 || _maxCount==0 || _totalSteps==0){
    ESP_LOGE("HS_Counter","call to config(%ld,%ld,%d) ignored: all parameters must be non-zero\n",_minCount,_maxCount,_totalSteps);
  } else {
    minCount=_minCount;
    maxCount=_maxCount;
    totalSteps=_totalSteps;
  }
  reset();
}

void HS_ExpCounter::reset(){
  nStep=0;
}

HS_ExpCounter::operator uint32_t(){
  return(minCount*pow((double)maxCount/(double)minCount,(double)nStep/(double)totalSteps));
}

HS_ExpCounter& HS_ExpCounter::operator++(){
  nStep++;
  if(nStep>totalSteps)
    nStep=0;
  return(*this);    
}

HS_ExpCounter HS_ExpCounter::operator++(int){
  HS_ExpCounter temp=*this;
  operator++();
  return(temp);
}

//////////////////////////////////////
