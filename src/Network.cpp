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
 
#if DK_ENABLE_CAPTIVE_DNS
#include <WiFiUdp.h>
#endif

#include "Network_HS.h"
#include "DomusKit.h"
#include "Utils.h"

using namespace Utils;

///////////////////////////////
// Bilingual captive portal helpers

static String portalBi(const char *th, const char *en){
  String s;
  s.reserve((unsigned int)(strlen(th)+strlen(en)+48));
  s+="<span class=\"th\">";
  s+=th;
  s+="</span><span class=\"en\">";
  s+=en;
  s+="</span>";
  return s;
}

static String formatSetupCode(const char *code){
  if(code==NULL || strlen(code)!=8)
    return String(code?code:"");
  String s;
  s.reserve(10);
  s+=code[0]; s+=code[1]; s+=code[2]; s+='-';
  s+=code[3]; s+=code[4]; s+='-';
  s+=code[5]; s+=code[6]; s+=code[7];
  return s;
}

static const char PORTAL_STYLE[]=
  "<style>"
  "*{box-sizing:border-box}"
  "body{margin:0;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;background:linear-gradient(160deg,#eef2ff,#f8fafc 45%,#ecfeff);min-height:100vh;color:#0f172a}"
  ".wrap{max-width:440px;margin:0 auto;padding:18px 14px 32px}"
  ".top{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px}"
  ".brand{font-weight:700;font-size:18px;letter-spacing:-.02em}"
  ".lang{display:flex;gap:4px;align-items:center;background:#fff;border:1px solid #e2e8f0;border-radius:999px;padding:4px 6px;font-size:13px;color:#94a3b8}"
  ".lang button{border:0;background:transparent;color:#64748b;font:inherit;font-weight:600;padding:4px 8px;border-radius:999px;cursor:pointer}"
  ".lang button.on{background:#2563eb;color:#fff}"
  ".card{background:#fff;border:1px solid #e2e8f0;border-radius:20px;box-shadow:0 12px 32px rgba(15,23,42,.08);padding:20px}"
  "h1{font-size:22px;margin:0 0 8px}"
  "p{color:#475569;line-height:1.45;margin:0 0 12px;font-size:14px;word-break:break-word}"
  "label{display:block;font-size:13px;font-weight:600;margin:14px 0 6px;color:#334155}"
  "input{width:100%;font-size:16px;padding:12px 13px;border:1px solid #cbd5e1;border-radius:12px;outline:none;background:#fff;color:#0f172a}"
  "input:focus{border-color:#2563eb;box-shadow:0 0 0 3px rgba(37,99,235,.15)}"
  ".row{display:flex;gap:8px}"
  ".row input{flex:1;min-width:0}"
  ".btn{border:0;border-radius:12px;font:inherit;font-weight:700;font-size:15px;padding:12px 16px;cursor:pointer;background:#2563eb;color:#fff;width:100%;margin-top:16px;display:inline-block;text-align:center;text-decoration:none}"
  ".btn.secondary{background:#f1f5f9;color:#0f172a;border:1px solid #e2e8f0}"
  ".btn.small{width:auto;margin:0;padding:11px 12px;font-size:14px;white-space:nowrap}"
  ".link{display:block;text-align:center;margin-top:12px;color:#2563eb;font-weight:600;text-decoration:none;font-size:14px}"
  ".alert{padding:11px 13px;border-radius:12px;font-size:14px;margin-bottom:12px;line-height:1.45}"
  ".err{background:#fef2f2;color:#b91c1c;border:1px solid #fecaca}"
  ".nets{display:flex;flex-direction:column;gap:8px;max-height:220px;overflow:auto;margin:10px 0 4px}"
  ".net{display:flex;align-items:center;justify-content:space-between;gap:10px;width:100%;text-align:left;border:1px solid #e2e8f0;border-radius:12px;background:#f8fafc;padding:10px 12px;font:inherit;color:inherit;cursor:pointer}"
  ".net.sel{border-color:#2563eb;background:#eff6ff}"
  ".net .ssid{font-weight:600;font-size:14px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
  ".sig{display:flex;align-items:center;gap:6px;color:#64748b;font-size:12px;white-space:nowrap}"
  ".bars{display:inline-flex;gap:2px;align-items:flex-end;height:14px}"
  ".bars i{width:3px;background:#16a34a;border-radius:1px;display:block}"
  ".bars i:nth-child(1){height:4px}.bars i:nth-child(2){height:7px}.bars i:nth-child(3){height:10px}.bars i:nth-child(4){height:13px}"
  ".bars.b1 i:nth-child(n+2),.bars.b2 i:nth-child(n+3),.bars.b3 i:nth-child(n+4){background:#d1d5db}"
  ".hint{font-size:12px;color:#64748b;margin-top:5px;line-height:1.4}"
  ".qrbox{text-align:center;margin:10px 0 2px}"
  ".qrbox svg{display:block;width:180px;height:180px;max-width:100%;margin:0 auto;border-radius:8px;background:#fff}"
  ".code{font-size:26px;letter-spacing:3px;font-weight:800;text-align:center;margin:8px 0 4px;font-variant-numeric:tabular-nums}"
  ".center{text-align:center}"
  ".spin{width:34px;height:34px;border:4px solid #dbeafe;border-top-color:#2563eb;border-radius:50%;margin:12px auto 16px;animation:s 1s linear infinite}"
  "@keyframes s{to{transform:rotate(360deg)}}"
  ".lang-en .th{display:none!important}"
  ".lang-th .en{display:none!important}"
  "</style>";

static const char PORTAL_SCRIPT[]=
  "<script>"
  "function setLang(l){"
  "var b=document.body;"
  "b.className=(b.className.replace(/\\blang-(th|en)\\b/g,'').replace(/\\s+/g,' ').trim()+' lang-'+l).trim();"
  "document.documentElement.lang=l;"
  "var t=document.getElementById('bth'),e=document.getElementById('ben');"
  "if(t)t.className=(l==='th'?'on':'');"
  "if(e)e.className=(l==='en'?'on':'');"
  "try{localStorage.setItem('dk_lang',l);}catch(err){}"
  "}"
  "(function(){"
  "var l=null;"
  "try{l=localStorage.getItem('dk_lang');}catch(err){}"
  "if(l!=='th'&&l!=='en')l=((navigator.language||'en').toLowerCase().indexOf('th')===0)?'th':'en';"
  "setLang(l);"
  "})();"
  "function togglePwd(){"
  "var i=document.getElementById('pwd');if(!i)return;"
  "var show=(i.type==='password');"
  "i.type=show?'text':'password';"
  "var a=document.getElementById('pwdOn'),b=document.getElementById('pwdOff');"
  "if(a&&b){a.style.display=show?'none':'inline';b.style.display=show?'inline':'none';}"
  "}"
  "function pick(el){"
  "var i=document.getElementById('ssid');if(!i)return;"
  "i.value=el.getAttribute('data-ssid')||'';"
  "var n=document.querySelectorAll('.net');"
  "for(var k=0;k<n.length;k++)n[k].classList.remove('sel');"
  "el.classList.add('sel');"
  "i.focus();"
  "}"
  "</script>";

static String portalPage(const String &content, int refreshSeconds=0){
  String html;
  html.reserve((unsigned int)(content.length()+7000));
  html+="<!doctype html><html lang=\"th\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>DomusKit Setup</title>";
  if(refreshSeconds>0){
    html+="<meta http-equiv=\"refresh\" content=\"";
    html+=(unsigned int)refreshSeconds;
    html+=";url=/wifi-status\">";
  }
  html+=PORTAL_STYLE;
  html+="</head><body class=\"lang-th\"><div class=\"wrap\"><div class=\"top\"><div class=\"brand\">DomusKit</div><div class=\"lang\"><button id=\"bth\" type=\"button\" onclick=\"setLang('th')\">ไทย</button><span>|</span><button id=\"ben\" type=\"button\" onclick=\"setLang('en')\">EN</button></div></div><div class=\"card\">";
  html+=content;
  html+="</div></div>";
  html+=PORTAL_SCRIPT;
  html+="</body></html>";
  return html;
}

static int wifiBars(int rssi){
  if(rssi>=-55) return 4;
  if(rssi>=-67) return 3;
  if(rssi>=-78) return 2;
  return 1;
}

static boolean parseSetupCode(const char *in, int inLen, char *out){
  int n=0;
  for(int i=0;i<inLen;i++){
    char ch=in[i];
    if(ch==' ' || ch=='-')
      continue;
    if(!isdigit((unsigned char)ch) || n>=8){
      out[0]='\0';
      return(false);
    }
    out[n++]=ch;
  }
  out[n]='\0';
  return(n==8);
}

static boolean portalHostIsLocal(const char *body){
  const char *p=body?strstr(body,"\r\n"):NULL;
  while(p && *p){
    p+=2;
    if(!*p)
      break;
    if(!strncasecmp(p,"Host:",5)){
      p+=5;
      while(*p==' ' || *p=='\t')
        p++;
      const char *e=p;
      while(*e && *e!='\r' && *e!='\n')
        e++;
      const char *colon=p;
      while(colon<e && *colon!=':')
        colon++;
      size_t n=(size_t)(colon-p);
      return(n==11 && !strncasecmp(p,"192.168.4.1",11));
    }
    p=strstr(p,"\r\n");
  }
  return(true);
}

static boolean portalIsProbePath(const char *path){
  static const char *probes[]={"/hotspot-detect.html","/library/test/success.html","/generate_204","/gen_204","/connecttest.txt","/ncsi.txt","/redirect"};
  for(size_t i=0;i<sizeof(probes)/sizeof(probes[0]);i++){
    if(!strcmp(path,probes[i]))
      return(true);
  }
  return(false);
}

static void sendPortalRedirect(NetworkClient &client){
  const char *resp="HTTP/1.1 302 Found\r\nLocation: http://192.168.4.1/\r\nConnection: close\r\n\r\n";
  LOG2("\n>>>>>>>>>> ");
  LOG2(client.remoteIP());
  LOG2(" >>>>>>>>>>\n");
  LOG2(resp);
  client.print(resp);
  LOG2("------------ SENT! --------------\n");
  delay(1);
  client.stop();
}

static String buildLandingContent(Network_HS &net, const String &error){
  String c;
  c.reserve(5000);
  if(error.length()>0){
    c+="<div class=\"alert err\">";
    c+=error;
    c+="</div>";
  }
  c+="<h1>";
  c+=portalBi("ตั้งค่าอุปกรณ์ DomusKit","Set up your DomusKit");
  c+="</h1><p>";
  c+=portalBi("เลือกเครือข่าย Wi-Fi หรือพิมพ์ชื่อเครือข่าย แล้วกรอกรหัสผ่านและรหัสตั้งค่าอุปกรณ์","Choose a Wi-Fi network or type its name, then enter the password and setup code.");
  c+="</p>";

  c+="<div style=\"display:flex;align-items:center;justify-content:space-between;margin-top:14px\"><label style=\"margin:0\">";
  c+=portalBi("เครือข่าย Wi-Fi ที่พบ","Wi-Fi networks");
  c+="</label><a class=\"btn secondary small\" href=\"/rescan\">";
  c+=portalBi("สแกนใหม่","Refresh");
  c+="</a></div><div class=\"nets\">";
  if(net.numSSID<=0){
    c+="<p style=\"margin:4px 0\">";
    c+=portalBi("ไม่พบเครือข่าย กรุณากดสแกนใหม่","No networks found. Tap Refresh.");
    c+="</p>";
  } else {
    for(int i=0;i<net.numSSID;i++){
      String ssid=Utils::escapeHTML(net.ssidList[i]);
      int rssi=net.rssiList?net.rssiList[i]:-100;
      c+="<button type=\"button\" class=\"net\" data-ssid=\"";
      c+=ssid;
      c+="\" onclick=\"pick(this)\"><span class=\"ssid\">";
      c+=ssid;
      c+="</span><span class=\"sig\"><span class=\"bars b";
      c+=(unsigned int)wifiBars(rssi);
      c+="\"><i></i><i></i><i></i><i></i></span>";
      c+=rssi;
      c+=" dBm</span></button>";
    }
  }
  c+="</div>";

  c+="<form action=\"/configure\" method=\"post\">";
  c+="<label for=\"ssid\">";
  c+=portalBi("ชื่อเครือข่าย Wi-Fi (SSID)","Wi-Fi network name (SSID)");
  c+="</label><input id=\"ssid\" name=\"network\" type=\"text\" maxlength=\"32\" required autocomplete=\"off\" value=\"";
  c+=Utils::escapeHTML(net.wifiData.ssid);
  c+="\" placeholder=\"My Wi-Fi\">";

  c+="<label for=\"pwd\">";
  c+=portalBi("รหัสผ่าน Wi-Fi","Wi-Fi password");
  c+="</label><div class=\"row\"><input id=\"pwd\" name=\"pwd\" type=\"password\" maxlength=\"64\" autocomplete=\"off\"><button type=\"button\" class=\"btn secondary small\" onclick=\"togglePwd()\"><span id=\"pwdOn\">";
  c+=portalBi("แสดง","Show");
  c+="</span><span id=\"pwdOff\" style=\"display:none\">";
  c+=portalBi("ซ่อน","Hide");
  c+="</span></button></div>";

  const char *cur=domusKit.getSetupCode();
  boolean haveCode=(cur!=NULL && strlen(cur)==8);
  c+="<label for=\"code\">";
  c+=portalBi("รหัสตั้งค่าอุปกรณ์ (8 หลัก)","HomeKit setup code (8 digits)");
  c+="</label><input id=\"code\" name=\"code\" type=\"tel\" inputmode=\"numeric\" pattern=\"[0-9]{8}\" maxlength=\"8\" autocomplete=\"off\" placeholder=\"";
  c+=haveCode?cur:"12345678";
  c+="\"><div class=\"hint\">";
  if(haveCode){
    c+=portalBi("รหัสปัจจุบัน: ","Current code: ");
    c+=formatSetupCode(cur);
    c+=portalBi(" (เว้นว่างไว้เพื่อใช้รหัสเดิม)"," (leave blank to keep current code)");
  } else {
    c+=portalBi("เว้นว่างไว้เพื่อใช้รหัสเดิม หรือกำหนดรหัส 8 หลักใหม่","Leave blank to keep the current code, or enter a new 8-digit code.");
  }
  c+="</div>";
  c+="<button class=\"btn\" type=\"submit\">";
  c+=portalBi("บันทึกและเชื่อมต่อ","Save & Connect");
  c+="</button></form><a class=\"link\" href=\"/cancel\">";
  c+=portalBi("ยกเลิกการตั้งค่า","Cancel setup");
  c+="</a>";
  return c;
}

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
    domusKit.resetWatchdog();
  }
}

///////////////////////////////

void Network_HS::scan(){

  domusKit.resetWatchdog();
  WiFi.scanDelete();
  domusKit.setStatus(HS_WIFI_SCANNING);
  int n=WiFi.scanNetworks();
  domusKit.resetWatchdog();

  if(ssidList){
    for(int j=0;j<numSSID;j++)
      free(ssidList[j]);
    free(ssidList);
  }
  ssidList=NULL;
  if(rssiList){
    free(rssiList);
    rssiList=NULL;
  }
  numSSID=0;

  if(n<=0){
    domusKit.resetWatchdog();
    return;
  }

  ssidList=(char **)hs_calloc(n,sizeof(char *));
  rssiList=(int *)hs_calloc(n,sizeof(int));

  for(int i=0;i<n;i++){
    int found=-1;
    for(int j=0;j<numSSID;j++){
      if(!strcmp(WiFi.SSID(i).c_str(),ssidList[j])){
        found=j;
        break;
      }
    }
    if(found<0){
      ssidList[numSSID]=(char *)hs_calloc(WiFi.SSID(i).length()+1,sizeof(char));
      sprintf(ssidList[numSSID],"%s",WiFi.SSID(i).c_str());
      rssiList[numSSID]=WiFi.RSSI(i);
      numSSID++;
    } else if(WiFi.RSSI(i)>rssiList[found]){
      rssiList[found]=WiFi.RSSI(i);
    }
  }

  // Sort unique networks by strongest RSSI first
  for(int i=1;i<numSSID;i++){
    int r=rssiList[i];
    char *s=ssidList[i];
    int j=i-1;
    while(j>=0 && rssiList[j]<r){
      rssiList[j+1]=rssiList[j];
      ssidList[j+1]=ssidList[j];
      j--;
    }
    rssiList[j+1]=r;
    ssidList[j+1]=s;
  }

  domusKit.resetWatchdog();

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

#if DK_ENABLE_CAPTIVE_DNS
static void processCaptiveDNS(WiFiUDP &udp){
  int packetSize=udp.parsePacket();
  if(packetSize<=0)
    return;

  if(packetSize<12 || packetSize>512){                  // ignore malformed/oversized datagrams
    uint8_t sink[64];
    while(udp.available()>0)
      udp.read(sink,sizeof(sink));
    return;
  }

  uint8_t query[512];
  int len=udp.read(query,sizeof(query));
  if(len!=packetSize || len<12)
    return;
  if((query[2]&0x80)!=0)                                // QR must be 0 (query)
    return;
  if((query[2]&0x78)!=0)                                // standard query opcode only
    return;
  uint16_t qdcount=(uint16_t)((query[4]<<8)|query[5]);
  if(qdcount<1)
    return;

  int pos=12;
  boolean rootFound=false;
  int labels=0;
  while(pos<len){
    uint8_t l=query[pos];
    if(l==0){
      pos++;
      rootFound=true;
      break;
    }
    if((l&0xC0)!=0 || l>63)                             // reject compression pointers / bad labels
      return;
    pos++;
    if(pos+(int)l>len)                                  // labels must never read past packet length
      return;
    pos+=(int)l;
    if(++labels>128)
      return;
  }
  if(!rootFound || pos+4>len)                           // need QTYPE + QCLASS after QNAME
    return;
  int questionEnd=pos+4;

  uint8_t resp[528];
  memcpy(resp,query,(size_t)questionEnd);
  resp[2]=(uint8_t)(0x84 | (query[2]&0x01));            // QR=1, AA=1, preserve RD
  resp[3]=0x80;                                         // RA=1, RCODE=0
  resp[4]=0; resp[5]=1;                                 // QDCOUNT=1
  resp[6]=0; resp[7]=1;                                 // ANCOUNT=1
  resp[8]=0; resp[9]=0;                                 // NSCOUNT=0
  resp[10]=0; resp[11]=0;                               // ARCOUNT=0

  int o=questionEnd;
  resp[o++]=0xC0; resp[o++]=0x0C;                       // pointer to question QNAME
  resp[o++]=0x00; resp[o++]=0x01;                       // TYPE A
  resp[o++]=0x00; resp[o++]=0x01;                       // CLASS IN
  resp[o++]=0x00; resp[o++]=0x00; resp[o++]=0x00; resp[o++]=60; // TTL 60
  resp[o++]=0x00; resp[o++]=0x04;                       // RDLENGTH 4
  IPAddress ip=WiFi.softAPIP();
  resp[o++]=(uint8_t)ip[0];
  resp[o++]=(uint8_t)ip[1];
  resp[o++]=(uint8_t)ip[2];
  resp[o++]=(uint8_t)ip[3];

  udp.beginPacket(udp.remoteIP(),udp.remotePort());
  udp.write(resp,(size_t)o);
  udp.endPacket();
}
#endif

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
    
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSSID,apPassword);             // start access point
#if DK_ENABLE_CAPTIVE_DNS
  WiFiUDP dnsUdp;
  dnsUdp.begin(53);                           // lightweight captive DNS on UDP port 53
#endif
  apServer.begin();

  LOG0("\nAccess Point Ready.  Terminating in %lu seconds\n",(unsigned long)(apAlarm.getDelayTime()/1000));

  apAlarm.start();                            // Access Point will shut down when timeout is reached
  apStatus=0;                                 // status will be "timed out" unless changed

  while(!apAlarm.expired()){                  // loop until we get timed out (which will be accelerated if save/cancel selected)

    domusKit.resetWatchdog();

    if(domusKit.controlButton && domusKit.controlButton->triggered(9999,3000)){
      LOG0("\n*** Access Point Terminated.  Restarting...\n\n");
      domusKit.setStatus(HS_AP_TERMINATED);
      domusKit.controlButton->wait();
#if DK_ENABLE_CAPTIVE_DNS
      dnsUdp.stop();
#endif
      domusKit.reboot();
    }

#if DK_ENABLE_CAPTIVE_DNS
    processCaptiveDNS(dnsUdp);
#endif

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
  } // AP loop

#if DK_ENABLE_CAPTIVE_DNS
  dnsUdp.stop();
#endif
  WiFi.softAPdisconnect(true);           // terminate connections and shut down captive access point
  delay(100);
  if(apStatus==1){
    LOG0("\n*** Access Point: Exiting and Saving Settings\n\n");
    return;
  } else {
    if(apStatus==0)
      LOG0("\n*** Access Point: Timed Out (%lu seconds).",(unsigned long)(apAlarm.getDelayTime()/1000));
    else
      LOG0("\n*** Access Point: Configuration Cancelled.");
    LOG0("  Restarting...\n\n");
    domusKit.setStatus(HS_AP_TERMINATED);
    domusKit.reboot();
  }
}

///////////////////////////////

void Network_HS::processRequest(char *body, char *formData){

  char method[8]="";
  char path[64]="";
  if(body){
    const char *sp=strchr(body,' ');
    if(sp){
      int ml=(int)(sp-body);
      if(ml>7)
        ml=7;
      for(int i=0;i<ml;i++)
        method[i]=body[i];
      const char *p=sp+1;
      int pl=0;
      while(*p && *p!=' ' && *p!='\r' && *p!='\n' && *p!='?' && pl<63)
        path[pl++]=*p++;
      path[pl]='\0';
    }
  }

  boolean isGet=!strcmp(method,"GET");
  boolean isPost=!strcmp(method,"POST");

  if(!portalHostIsLocal(body) || (isGet && portalIsProbePath(path))){
    sendPortalRedirect(client);
    return;
  }

  String messageBody;
  int refreshSeconds=0;

  if(isPost && !strcmp(path,"/configure") && strcasestr(body,"application/x-www-form-urlencoded")){

    domusKit.resetWatchdog();
    LOG2(formData);
    LOG2("\n------------ END DATA! ------------\n");
    LOG1("In Post Configure...\n");

    char ssidBuf[MAX_SSID+1]="";
    char pwdBuf[MAX_PWD+1]="";
    getFormValue(formData,"network",ssidBuf,MAX_SSID);
    getFormValue(formData,"pwd",pwdBuf,MAX_PWD);

    char codeBuf[32]="";
    char codeClean[10]="";
    int codeLen=getFormValue(formData,"code",codeBuf,sizeof(codeBuf)-1);
    boolean codeOK=true;
    if(codeLen>0){
      codeOK=parseSetupCode(codeBuf,codeLen,codeClean);
      if(codeOK && !allowedCode(codeClean))
        codeOK=false;
    }

    if(!codeOK){
      domusKit.setStatus(HS_AP_CONNECTED);
      String err;
      err+="<span class=\"th\">รหัสตั้งค่าไม่ถูกต้อง ต้องเป็นตัวเลข 8 หลักและไม่เป็นรหัสที่ง่ายเกินไป</span>";
      err+="<span class=\"en\">Invalid setup code. Use 8 digits and avoid simple codes.</span>";
      messageBody=buildLandingContent(*this,err);
    } else {
      strcpy(wifiData.ssid,ssidBuf);
      strcpy(wifiData.pwd,pwdBuf);
      if(codeClean[0])
        strcpy(setupCode,codeClean);
      else
        setupCode[0]='\0';
      domusKit.setStatus(HS_WIFI_CONNECTING);
      String waitStr;
      waitStr+=(unsigned int)(domusKit.wifiTimeCounter/1000);
      messageBody+="<div class=\"spin\"></div><h1 class=\"center\">";
      messageBody+=portalBi("กำลังเชื่อมต่อ...","Connecting...");
      messageBody+="</h1><p class=\"center\">";
      messageBody+=portalBi("เครือข่าย: ","Network: ");
      messageBody+="<b>";
      messageBody+=Utils::escapeHTML(wifiData.ssid);
      messageBody+="</b></p><p class=\"center\">";
      messageBody+=portalBi("กรุณารอ ","Please wait ");
      messageBody+=waitStr;
      messageBody+=portalBi(" วินาที ระบบกำลังตรวจสอบการเชื่อมต่อ"," seconds while the connection is tested.");
      messageBody+="</p><a class=\"btn secondary\" href=\"/cancel\">";
      messageBody+=portalBi("ยกเลิก","Cancel");
      messageBody+="</a>";
      refreshSeconds=(int)(domusKit.wifiTimeCounter/1000);
      if(refreshSeconds<1)
        refreshSeconds=1;
      domusKit.wifiTimeCounter++;
      WiFi.begin(wifiData.ssid,wifiData.pwd);
      domusKit.resetWatchdog();
    }

  } else

  if(isGet && !strcmp(path,"/wifi-status")){

    domusKit.resetWatchdog();
    LOG1("In Get WiFi Status...\n");

    if(WiFi.status()!=WL_CONNECTED){
      if(wifiData.ssid[0])
        WiFi.begin(wifiData.ssid,wifiData.pwd);
      domusKit.resetWatchdog();
      String waitStr;
      waitStr+=(unsigned int)(domusKit.wifiTimeCounter/1000);
      messageBody+="<div class=\"spin\"></div><h1 class=\"center\">";
      messageBody+=portalBi("กำลังเชื่อมต่อ...","Connecting...");
      messageBody+="</h1><p class=\"center\">";
      messageBody+=portalBi("เครือข่าย: ","Network: ");
      messageBody+="<b>";
      messageBody+=Utils::escapeHTML(wifiData.ssid);
      messageBody+="</b></p><p class=\"center\">";
      messageBody+=portalBi("รอ ","Waiting ");
      messageBody+=waitStr;
      messageBody+=portalBi(" วินาที เพื่อตรวจสอบการเชื่อมต่อ"," seconds to check for a connection.");
      messageBody+="</p>";
      uint32_t remaining=apAlarm.getRemainingTime();
      if(remaining>0){
        messageBody+="<p class=\"center\">";
        messageBody+=portalBi("Access Point จะปิดใน ","Access Point closes in ");
        messageBody+=(unsigned int)(remaining/1000);
        messageBody+=portalBi(" วินาที"," seconds");
        messageBody+="</p>";
      }
      messageBody+="<a class=\"btn secondary\" href=\"/cancel\">";
      messageBody+=portalBi("ยกเลิก","Cancel");
      messageBody+="</a>";
      refreshSeconds=(int)(domusKit.wifiTimeCounter/1000);
      if(refreshSeconds<1)
        refreshSeconds=1;
      domusKit.wifiTimeCounter++;

    } else {

      domusKit.setStatus(HS_AP_CONNECTED);
      if(strlen(setupCode)==8){
        domusKit.setPairingCode(setupCode,false);
        setupCode[0]='\0';
      }
      if(apStatus!=1){
        apStatus=1;
        apAlarm.start(120000);                          // keep success/QR page available for 2 minutes
      }

      const char *code=domusKit.getSetupCode();
      String svg=domusKit.getQRSvg(180);
      messageBody+="<h1 class=\"center\">";
      messageBody+=portalBi("เชื่อมต่อสำเร็จ!","Connected!");
      messageBody+="</h1><p class=\"center\">";
      messageBody+=portalBi("เชื่อมต่อกับ ","Connected to ");
      messageBody+="<b>";
      messageBody+=Utils::escapeHTML(wifiData.ssid);
      messageBody+="</b></p>";
      if(svg.length()>0){
        messageBody+="<div class=\"qrbox\">";
        messageBody+=svg;
        messageBody+="</div>";
      }
      if(code!=NULL && strlen(code)==8){
        messageBody+="<div class=\"code\">";
        messageBody+=formatSetupCode(code);
        messageBody+="</div><p class=\"center\">";
        messageBody+=portalBi("สแกน QR หรือกรอกรหัสนี้ในแอป Apple Home","Scan the QR code or enter this code in the Apple Home app.");
        messageBody+="</p>";
      } else {
        messageBody+="<div class=\"alert err\">";
        messageBody+=portalBi("ไม่สามารถอ่านรหัสตั้งค่าปัจจุบันได้ กรุณาตั้งรหัสใหม่","Current setup code is unknown. Please set a new code.");
        messageBody+="</div>";
      }
      messageBody+="<form action=\"/save\" method=\"post\"><button class=\"btn\" type=\"submit\">";
      messageBody+=portalBi("เสร็จสิ้น","Done");
      messageBody+="</button></form>";
    }

  } else

  if(isGet && !strcmp(path,"/rescan")){
    scan();
    domusKit.setStatus(HS_AP_CONNECTED);
    sendPortalRedirect(client);
    return;

  } else

  if(isGet && (!strcmp(path,"/") || !strcmp(path,"/domuskit-landing"))){
    LOG1("In Landing Page...\n");
    domusKit.setStatus(HS_AP_CONNECTED);
    domusKit.wifiTimeCounter.reset();
    messageBody=buildLandingContent(*this,String(""));

  } else

  if(isPost && !strcmp(path,"/save")){
    char codeBuf[32]="";
    char codeClean[10]="";
    int codeLen=getFormValue(formData,"code",codeBuf,sizeof(codeBuf)-1);
    boolean codeOK=true;
    if(codeLen>0){
      codeOK=parseSetupCode(codeBuf,codeLen,codeClean);
      if(codeOK && !allowedCode(codeClean))
        codeOK=false;
      if(codeOK)
        strcpy(setupCode,codeClean);
    }
    if(!codeOK){
      String err;
      err+="<span class=\"th\">รหัสตั้งค่าไม่ถูกต้อง ต้องเป็นตัวเลข 8 หลักและไม่เป็นรหัสที่ง่ายเกินไป</span>";
      err+="<span class=\"en\">Invalid setup code. Use 8 digits and avoid simple codes.</span>";
      messageBody+="<div class=\"alert err\">";
      messageBody+=err;
      messageBody+="</div><a class=\"btn secondary\" href=\"/\">";
      messageBody+=portalBi("กลับไปตั้งค่า","Back to setup");
      messageBody+="</a>";
    } else {
      if(strlen(setupCode)==8){
        domusKit.setPairingCode(setupCode,false);
        setupCode[0]='\0';
      }
      messageBody+="<h1 class=\"center\">";
      messageBody+=portalBi("บันทึกการตั้งค่าแล้ว!","Settings saved!");
      messageBody+="</h1><p class=\"center\">";
      messageBody+=portalBi("อุปกรณ์กำลังรีสตาร์ท...","Restarting DomusKit...");
      messageBody+="</p>";
      apAlarm.start(2000);
      apStatus=1;
    }

  } else

  if(isGet && !strcmp(path,"/cancel")){
    messageBody+="<h1 class=\"center\">";
    messageBody+=portalBi("ยกเลิกการตั้งค่าแล้ว","Configuration canceled");
    messageBody+="</h1><p class=\"center\">";
    messageBody+=portalBi("อุปกรณ์กำลังรีสตาร์ท...","Restarting DomusKit...");
    messageBody+="</p>";
    apAlarm.start(2000);
    apStatus=-1;

  } else {
    sendPortalRedirect(client);
    return;
  }

  String page=portalPage(messageBody,refreshSeconds);
  const char *responseHead="HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n";

  LOG2("\n>>>>>>>>>> ");
  LOG2(client.remoteIP());
  LOG2(" >>>>>>>>>>\n");
  LOG2(responseHead);
  LOG2(page);
  LOG2("\n");
  client.print(responseHead);
  client.print(page);
  LOG2("------------ SENT! --------------\n");
  delay(1);
  client.stop();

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
