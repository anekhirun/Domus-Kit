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
 
#include <ESPmDNS.h>
#include <sodium.h>
#include <mbedtls/version.h>
#include <esp_random.h>
#include <ctype.h>

#include "HAP.h"

//////////////////////////////////////
// Pair-Setup session state (owned by pairClient)

static SRP6A *pairSrp=NULL;

static const unsigned long PAIR_SETUP_TIMEOUT_MS=60000;

void HAPClient::cancelPairSetup(HAPClient *owner){

  if(owner!=NULL && pairClient!=owner)
    return;

  delete pairSrp;
  pairSrp=NULL;
  pairStatus=pairState_M1;
  pairClient=NULL;
  pairSessionStartMs=0;
}

//////////////////////////////////////

boolean HAPClient::pairSessionIsActive(){

  if(pairClient==NULL)
    return false;

  if((int32_t)(millis()-pairSessionStartMs)>(int32_t)PAIR_SETUP_TIMEOUT_MS)
    return false;

  for(auto it=domusKit.hapList.begin(); it!=domusKit.hapList.end(); ++it){
    if(&*it==pairClient)
      return pairClient->client.connected();
  }

  return false;
}

//////////////////////////////////////

static void recordPairSetupFailure(){

  static const unsigned long backoffSec[]={1,2,4,8,15,30};

  if(HAPClient::pairFailCount<6)
    HAPClient::pairFailCount++;

  uint8_t idx=HAPClient::pairFailCount-1;
  if(idx>5)
    idx=5;

  unsigned long cooldownUntil=millis()+backoffSec[idx]*1000UL;
  HAPClient::pairCooldownUntilMs=(cooldownUntil==0)?1:cooldownUntil;
}

//////////////////////////////////////
// Bounded socket helpers

static boolean readExact(NetworkClient &client, uint8_t *dst, size_t len, uint32_t timeoutMs=500){

  size_t got=0;
  unsigned long start=millis();

  while(got<len){
    int avail=client.available();
    if(avail>0){
      size_t want=len-got;
      if((size_t)avail<want)
        want=(size_t)avail;
      int n=client.read(dst+got,want);
      if(n>0){
        got+=(size_t)n;
        continue;
      }
    }
    if(!client.connected())
      return false;
    if((int32_t)(millis()-start)>=(int32_t)timeoutMs)
      return false;
    delay(1);
  }
  return true;
}

//////////////////////////////////////

static boolean writeAll(NetworkClient &client, const uint8_t *data, size_t len, uint32_t timeoutMs=2000){

  size_t sent=0;
  unsigned long start=millis();

  while(sent<len){
    size_t written=client.write(data+sent,len-sent);
    if(written>0){
      sent+=written;
      continue;
    }
    if(!client.connected())
      return false;
    if((int32_t)(millis()-start)>=(int32_t)timeoutMs)
      return false;
    delay(1);
  }
  return true;
}

//////////////////////////////////////
// HTTP header parsing helper (Content-Length bounded to maxLen)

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

//////////////////////////////////////
// Returns 1 if complete header parsed, 0 if header terminator not yet present, -1 if malformed

static int parseHTTPHeader(uint8_t *httpBuf, char *&headerEnd, int &cLen, size_t &expectedLen){

  char *p=strstr((char *)httpBuf,"\r\n\r\n");
  if(!p)
    return 0;

  *p='\0';
  headerEnd=p;
  size_t headerLen=(size_t)(p-(char *)httpBuf);

  if(!parseContentLengthHeader((char *)httpBuf,HAPClient::MAX_HTTP,cLen) ||
     headerLen+4+(size_t)cLen>(size_t)HAPClient::MAX_HTTP)
    return -1;

  expectedLen=headerLen+4+(size_t)cLen;
  return 1;
}

//////////////////////////////////////

static void generateRandomSetupCode(char *code, Network_HS &net){
  do {
    uint32_t r=0;
    esp_fill_random(&r,sizeof(r));
    snprintf(code,9,"%08lu",(unsigned long)(1u+(r%99999998u)));
  } while(!net.allowedCode(code));
}

static void generateRandomSetupID(char *id){
  static const char chars[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  int i=0;
  while(i<4){
    uint8_t b=0;
    esp_fill_random(&b,1);
    if(b<252)
      id[i++]=chars[b%36];
  }
  id[4]='\0';
}

//////////////////////////////////////

void HAPClient::init(){

  size_t len=0;                                 // required to read blobs from NVS

#if DK_ENABLE_OTA
  if(strlen(domusKit.spanOTA.otaPwd)==0){                                 // OTA password has not been specified in sketch
    if(nvs_get_str(domusKit.otaNVS,"OTADATA",NULL,&len)==ESP_OK && len>0 && len<=sizeof(domusKit.spanOTA.otaPwd)){
      size_t cap=sizeof(domusKit.spanOTA.otaPwd);
      if(nvs_get_str(domusKit.otaNVS,"OTADATA",domusKit.spanOTA.otaPwd,&cap)!=ESP_OK)
        domusKit.spanOTA.setPassword(DEFAULT_OTA_PASSWORD);
    } else {                                                              // otherwise...
      domusKit.spanOTA.setPassword(DEFAULT_OTA_PASSWORD);                 // ...use default password
    }
  }
#endif
  
  domusKit.activeSetupCode[0]='\0';
  if(nvs_get_str(domusKit.hapNVS,"AUTOCODE",NULL,&len)==ESP_OK && len==sizeof(domusKit.activeSetupCode)){
    size_t cap=sizeof(domusKit.activeSetupCode);
    if(nvs_get_str(domusKit.hapNVS,"AUTOCODE",domusKit.activeSetupCode,&cap)==ESP_OK && strlen(domusKit.activeSetupCode)==8){
      boolean valid=true;
      for(int i=0;i<8;i++){
        if(!isdigit((unsigned char)domusKit.activeSetupCode[i])){
          valid=false;
          break;
        }
      }
      if(!valid || !domusKit.network.allowedCode(domusKit.activeSetupCode))
        domusKit.activeSetupCode[0]='\0';
    } else {
      domusKit.activeSetupCode[0]='\0';
    }
  }

  if(!strlen(domusKit.qrID)){                                             // if Setup ID has not been specified in sketch
    if(nvs_get_str(domusKit.hapNVS,"SETUPID",NULL,&len)==ESP_OK && len==sizeof(domusKit.qrID)){  // check for saved value
      size_t cap=sizeof(domusKit.qrID);
      if(nvs_get_str(domusKit.hapNVS,"SETUPID",domusKit.qrID,&cap)!=ESP_OK || strlen(domusKit.qrID)!=4){
        if(domusKit.autoSetupCode){
          generateRandomSetupID(domusKit.qrID);
          nvs_set_str(domusKit.hapNVS,"SETUPID",domusKit.qrID);
          nvs_commit(domusKit.hapNVS);
        } else {
          sprintf(domusKit.qrID,"%s",DEFAULT_QR_ID);
        }
      }
    } else if(domusKit.autoSetupCode){
      generateRandomSetupID(domusKit.qrID);                               // unique per-device Setup ID
      nvs_set_str(domusKit.hapNVS,"SETUPID",domusKit.qrID);
      nvs_commit(domusKit.hapNVS);
    } else {
      sprintf(domusKit.qrID,"%s",DEFAULT_QR_ID);                          // use default
    }
  }

  TempBuffer<Verification> verifyData;
  boolean hasVerifyData=false;
  if(nvs_get_blob(domusKit.srpNVS,"VERIFYDATA",NULL,&len)==ESP_OK && len==sizeof(Verification)){
    size_t vLen=verifyData.len();
    if(nvs_get_blob(domusKit.srpNVS,"VERIFYDATA",verifyData,&vLen)==ESP_OK && vLen==verifyData.len())
      hasVerifyData=true;
  }

  if(hasVerifyData && strlen(domusKit.activeSetupCode)==8){
    uint8_t savedSalt[16];
    size_t saltLen=sizeof(savedSalt);
    if(nvs_get_blob(domusKit.hapNVS,"AUTOSALT",savedSalt,&saltLen)!=ESP_OK || saltLen!=sizeof(savedSalt) ||
       memcmp(savedSalt,verifyData.get()->salt,sizeof(savedSalt))!=0){
      domusKit.activeSetupCode[0]='\0';                                 // stale AUTOCODE: resync/ignore below
    }
  }

  if(hasVerifyData && !domusKit.autoSetupCode && strlen(domusKit.activeSetupCode)==0){
    SRP6A *srp=new SRP6A;
    boolean matches=srp->verifySetupCode(domusKit.defaultSetupCode,verifyData);
    delete srp;
    if(matches){
      sprintf(domusKit.activeSetupCode,"%s",domusKit.defaultSetupCode);
      nvs_set_str(domusKit.hapNVS,"AUTOCODE",domusKit.activeSetupCode);
      nvs_set_blob(domusKit.hapNVS,"AUTOSALT",verifyData.get()->salt,sizeof(verifyData.get()->salt));
      nvs_commit(domusKit.hapNVS);
    }
  }

  if(!hasVerifyData || (domusKit.autoSetupCode && strlen(domusKit.activeSetupCode)==0)){
    if(domusKit.autoSetupCode){
      char code[9];
      generateRandomSetupCode(code,domusKit.network);                     // unique per-device Setup Code
      domusKit.setPairingCode(code,false);                                // saves VERIFYDATA + AUTOCODE
    } else {
      domusKit.setPairingCode(domusKit.defaultSetupCode,false);           // create and save verification from default Pairing Setup Code
    }
  }
  boolean newAccessory=false;
  if(nvs_get_blob(domusKit.hapNVS,"ACCESSORY",NULL,&len)!=ESP_OK || len!=sizeof(accessory)){
    newAccessory=true;
  } else {
    len=sizeof(accessory);
    if(nvs_get_blob(domusKit.hapNVS,"ACCESSORY",&accessory,&len)!=ESP_OK)
      newAccessory=true;
  }

  if(newAccessory){
    LOG0("Generating new random Accessory ID and Long-Term Ed25519 Signature Keys...\n\n");
    uint8_t buf[6];
    char cBuf[18];
    
    randombytes_buf(buf,6);                                              // generate 6 random bytes using libsodium (which uses the ESP32 hardware-based random number generator)
    sprintf(cBuf,"%02X:%02X:%02X:%02X:%02X:%02X",                        // create ID in form "XX:XX:XX:XX:XX:XX" (HAP Table 6-7)
      buf[0],buf[1],buf[2],buf[3],buf[4],buf[5]);

    memcpy(accessory.ID,cBuf,17);                                        // copy into Accessory ID for permanent storage
    crypto_sign_keypair(accessory.LTPK,accessory.LTSK);                  // generate new random set of keys using libsodium public-key signature
    
    nvs_set_blob(domusKit.hapNVS,"ACCESSORY",&accessory,sizeof(accessory));       // update data
    nvs_commit(domusKit.hapNVS);                                                  // commit to NVS
  }

  if(nvs_get_blob(domusKit.hapNVS,"CONTROLLERS",NULL,&len)==ESP_OK && len>0 && (len % sizeof(Controller))==0 && (len/sizeof(Controller))<=MAX_CONTROLLERS){  // if found long-term Controller Pairings data from NVS
    TempBuffer<Controller> tBuf(len/sizeof(Controller));
    if(nvs_get_blob(domusKit.hapNVS,"CONTROLLERS",tBuf.get(),&len)==ESP_OK){  // retrieve data
      for(int i=0;i<tBuf.size();i++){
        if(tBuf[i].allocated)
          controllerList.push_back(tBuf[i]);
      }
    }
  }
  
  printControllers();                                                         

  if(nvs_get_blob(domusKit.hapNVS,"HAPHASH",NULL,&len)==ESP_OK && len==sizeof(domusKit.hapConfig)){  // if found HAP HASH structure
    len=sizeof(domusKit.hapConfig);
    if(nvs_get_blob(domusKit.hapNVS,"HAPHASH",&domusKit.hapConfig,&len)!=ESP_OK){
      LOG0("Resetting Database Hash...\n");
      nvs_set_blob(domusKit.hapNVS,"HAPHASH",&domusKit.hapConfig,sizeof(domusKit.hapConfig));     // save data (will default to all zero values, which will then be updated below)
      nvs_commit(domusKit.hapNVS);                                                                // commit to NVS
    }
  } else {
    LOG0("Resetting Database Hash...\n");
    nvs_set_blob(domusKit.hapNVS,"HAPHASH",&domusKit.hapConfig,sizeof(domusKit.hapConfig));     // save data (will default to all zero values, which will then be updated below)
    nvs_commit(domusKit.hapNVS);                                                                // commit to NVS
  }

  if(domusKit.updateDatabase(false)){       // create Configuration Number and Loop vector
    LOG0("\nAccessory configuration has changed.  Updating configuration number to %d\n",domusKit.hapConfig.configNumber);
  }
  else{
    LOG0("\nAccessory configuration number: %d\n",domusKit.hapConfig.configNumber);
  }

  LOG0("\n");

}

//////////////////////////////////////

void HAPClient::processRequest(){

  TempBuffer<uint8_t> httpBuf(MAX_HTTP+1);         // leave room for null character added below
  int nBytes=0;
  char *headerEnd=NULL;
  int cLen=0;
  size_t expectedLen=0;
  boolean headerParsed=false;
  unsigned long readStart=millis();
  const uint32_t readTimeoutMs=500;

  if(cPair){                                       // expecting encrypted message
    LOG2("<<<< #### ");
    LOG2(client.remoteIP());
    LOG2(" #### <<<<\n");

    nBytes=receiveEncrypted(httpBuf,MAX_HTTP);     // decrypt and return number of bytes read

    if(!nBytes){                                   // decryption failed (error message already printed in function)
      badRequestError();
      return;
    }

    while(true){                                   // collect all frames needed to complete the HTTP request
      httpBuf[nBytes]='\0';

      if(!headerParsed){
        int r=parseHTTPHeader(httpBuf,headerEnd,cLen,expectedLen);
        if(r<0){
          badRequestError();
          LOG0("\n*** ERROR:  Malformed HTTP request (invalid Content-Length)\n\n");
          return;
        }
        if(r>0)
          headerParsed=true;
      }

      if(headerParsed && (size_t)nBytes>=expectedLen)
        break;

      if(nBytes>=MAX_HTTP){
        badRequestError();
        LOG0("\n*** ERROR:  HTTP message exceeds maximum allowed (%d)\n\n",MAX_HTTP);
        return;
      }

      if((int32_t)(millis()-readStart)>=(int32_t)readTimeoutMs){
        badRequestError();
        LOG0("\n*** ERROR:  Timeout reading HTTP request\n\n");
        return;
      }

      if(client.available()>0){
        int prev=nBytes;
        int got=receiveEncrypted(httpBuf,MAX_HTTP,nBytes);
        if(!got){
          badRequestError();
          return;
        }
        nBytes=got;
        if(nBytes==prev)
          delay(1);
      } else {
        if(!client.connected()){
          badRequestError();
          LOG0("\n*** ERROR:  Connection closed before HTTP request complete\n\n");
          return;
        }
        delay(1);
      }
    }

  } else {                                         // expecting plaintext message
    LOG2("<<<<<<<<< ");
    LOG2(client.remoteIP());
    LOG2(" <<<<<<<<<\n");

    while(true){                                   // read incrementally until headers + Content-Length body complete
      while(client.available()>0){
        if(nBytes>=MAX_HTTP){
          badRequestError();
          LOG0("\n*** ERROR:  HTTP message exceeds maximum allowed (%d)\n\n",MAX_HTTP);
          return;
        }
        size_t want=(size_t)MAX_HTTP-(size_t)nBytes;
        int avail=client.available();
        if((size_t)avail<want)
          want=(size_t)avail;
        int n=client.read(httpBuf.get()+nBytes,want);
        if(n<=0)
          break;
        nBytes+=n;
      }

      httpBuf[nBytes]='\0';

      if(!headerParsed){
        int r=parseHTTPHeader(httpBuf,headerEnd,cLen,expectedLen);
        if(r<0){
          badRequestError();
          LOG0("\n*** ERROR:  Malformed HTTP request (invalid Content-Length)\n\n");
          return;
        }
        if(r>0)
          headerParsed=true;
      }

      if(headerParsed && (size_t)nBytes>=expectedLen)
        break;

      if(nBytes>=MAX_HTTP){
        badRequestError();
        LOG0("\n*** ERROR:  HTTP message exceeds maximum allowed (%d)\n\n",MAX_HTTP);
        return;
      }

      if((int32_t)(millis()-readStart)>=(int32_t)readTimeoutMs){
        badRequestError();
        LOG0("\n*** ERROR:  Timeout reading HTTP request\n\n");
        return;
      }

      if(!client.connected() && client.available()==0){
        badRequestError();
        LOG0("\n*** ERROR:  Connection closed before HTTP request complete\n\n");
        return;
      }

      delay(1);
    }
  } // encrypted/plaintext

  httpBuf[nBytes]='\0';   // add null character to enable string functions

  char *body=(char *)httpBuf.get();   // char pointer to start of HTTP Body

  if(!headerParsed || !headerEnd){
    badRequestError();
    LOG0("\n*** ERROR:  Malformed HTTP request (can't find blank line indicating end of BODY)\n\n");
    return;
  }

  uint8_t *content=(uint8_t *)headerEnd+4;    // byte pointer to start of optional HTTP Content

  if((size_t)nBytes!=strlen(body)+4+(size_t)cLen){
    badRequestError();
    LOG0("\n*** ERROR:  Malformed HTTP request (Content-Length plus Body Length does not equal total number of bytes read)\n\n");
    return;
  }

  LOG2(body);
  LOG2("\n------------ END BODY! ------------\n");

  if(!strncmp(body,"POST ",5)){                                                                                        // this is a POST request

    if(cLen==0){
      badRequestError();
      LOG0("\n*** ERROR:  HTTP POST request contains no Content\n\n");
    }
           
    else if(!strncmp(body,"POST /pair-setup ",17) && strstr(body,"Content-Type: application/pairing+tlv8"))            // POST PAIR-SETUP               
      postPairSetupURL(content,cLen);

    else if(!strncmp(body,"POST /pair-verify ",18) && strstr(body,"Content-Type: application/pairing+tlv8"))           // POST PAIR-VERIFY 
      postPairVerifyURL(content,cLen);
            
    else if(!strncmp(body,"POST /pairings ",15) && strstr(body,"Content-Type: application/pairing+tlv8"))              // POST PAIRINGS                
      postPairingsURL(content,cLen);

    else {
      notFoundError();
      LOG0("\n*** ERROR:  Bad POST request - URL not found\n\n");
    }
    
    return;                          
  } // POST request
          
  if(!strncmp(body,"PUT ",4)){                                                                                         // this is a PUT request

    if(cLen==0){
      badRequestError();
      LOG0("\n*** ERROR:  HTTP PUT request contains no Content\n\n");
      return;
    }

    LOG2((char *)content);
    LOG2("\n------------ END JSON! ------------\n");    
           
    if(!strncmp(body,"PUT /characteristics ",21) && strstr(body,"Content-Type: application/hap+json"))                 // PUT CHARACTERISTICS              
      putCharacteristicsURL((char *)content);

    else if(!strncmp(body,"PUT /prepare ",13) && strstr(body,"Content-Type: application/hap+json"))                    // PUT PREPARE
      putPrepareURL((char *)content);

    else {
      notFoundError();
      LOG0("\n*** ERROR:  Bad PUT request - URL not found\n\n");
    }
    
    return;                  
        
  } // PUT request           
      
  if(!strncmp(body,"GET ",4)){                                                                                         // this is a GET request

#if DK_ENABLE_WEBLOG
    int refreshTime;
#endif
                    
    if(!strncmp(body,"GET /accessories ",17))                                                                          // GET ACCESSORIES
      getAccessoriesURL();

    else if(!strncmp(body,"GET /characteristics?",21))                                                                 // GET CHARACTERISTICS
      getCharacteristicsURL(body+21);

#if DK_ENABLE_WEBLOG
    else if(domusKit.webLog.isEnabled && domusKit.webLog.checkJSON(body+4))                                            // OPTIONAL (NON-HAP) STATUS JSON REQUEST
      getStatusJSON(this,NULL,NULL);

    else if(domusKit.webLog.isEnabled && (refreshTime=domusKit.webLog.check(body+4))>=0)                               // OPTIONAL (NON-HAP) STATUS REQUEST
      getStatusURL(this,NULL,NULL,refreshTime);
#endif

    else {
      notFoundError();
      LOG0("\n*** ERROR:  Bad GET request - URL not found\n\n");
    }
    
    return;                  

  } // GET request
      
  badRequestError();
  LOG0("\n*** ERROR:  Unknown or malformed HTTP request\n\n");
                        
} // processHAP

//////////////////////////////////////

int HAPClient::notFoundError(){

  char s[]="HTTP/1.1 404 Not Found\r\n\r\n";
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

int HAPClient::badRequestError(){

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

int HAPClient::unauthorizedError(){

  char s[]="HTTP/1.1 470 Connection Authorization Required\r\n\r\n";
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

void HAPClient::createHKDF(uint8_t *outputKey, uint8_t *inputKey, int inputLen, const char *salt, const char *info){

  uint8_t masterKey[crypto_kdf_hkdf_sha512_KEYBYTES];
  crypto_kdf_hkdf_sha512_extract(masterKey,(unsigned char *)salt,strlen(salt),(unsigned char *)inputKey,inputLen);
  crypto_kdf_hkdf_sha512_expand(outputKey,32,info,strlen(info),masterKey);
}

//////////////////////////////////////

int HAPClient::postPairSetupURL(uint8_t *content, size_t len){

  HAPTLV iosTLV;
  HAPTLV responseTLV;
  HAPTLV subTLV;

  auto resetPairSetup = [&](){ cancelPairSetup(this); };

  iosTLV.unpack(content,len);
  if(domusKit.getLogLevel()>1)
    iosTLV.print();
  LOG2("------------ END TLVS! ------------\n");

  LOG1("In Pair Setup #%d (%s)...",clientNumber,client.remoteIP().toString().c_str());
  
  auto itState=iosTLV.find(kTLVType_State);

  if(iosTLV.len(itState)!=1){                                   // missing STATE TLV
    LOG0("\n*** ERROR: Missing or invalid 'State' TLV\n\n");
    badRequestError();                                          // return with 400 error, which closes connection      
    resetPairSetup();
    return(0);
  }

  int tlvState=itState->getVal();

  if(nAdminControllers() && !domusKit.getAdditionalPairing()){  // error: Device already paired (i.e. there is at least one admin Controller) and no additional Pair-Setup window open
    LOG0("\n*** ERROR: Device already paired!\n\n");
    responseTLV.add(kTLVType_State,tlvState+1);             // set response STATE to requested state+1 (which should match the state that was expected by the controller)
    responseTLV.add(kTLVType_Error,tagError_Unavailable);   // set Error=Unavailable
    tlvRespond(responseTLV);                                // send response to client
    resetPairSetup();
    return(0);
  };

  if(pairCooldownUntilMs!=0){
    if((int32_t)(millis()-pairCooldownUntilMs)<0){               // Pair-Setup brute-force cooldown active
      LOG0("\n*** ERROR: Pair-Setup temporarily unavailable (cooling down)\n\n");
      responseTLV.add(kTLVType_State,tlvState+1);
      responseTLV.add(kTLVType_Error,tagError_Busy);
      tlvRespond(responseTLV);
      return(0);
    }
    pairCooldownUntilMs=0;
  }

  if(pairClient!=NULL && pairClient!=this){
    if(pairSessionIsActive()){
      LOG0("\n*** ERROR: Pair-Setup already in progress with another client\n\n");
      responseTLV.add(kTLVType_State,tlvState+1);
      responseTLV.add(kTLVType_Error,tagError_Busy);
      tlvRespond(responseTLV);
      return(0);
    }
    cancelPairSetup(NULL);                                    // owner disconnected or timed out - clear stale session
  } else if(pairClient==this && (int32_t)(millis()-pairSessionStartMs)>(int32_t)PAIR_SETUP_TIMEOUT_MS){
    cancelPairSetup(this);
  }

  LOG1("Found <M%d>.  Expected <M%d>.\n",tlvState,pairStatus);

  if(tlvState!=pairStatus){                                         // error: Device is not yet paired, but out-of-sequence pair-setup STATE was received
    LOG0("\n*** ERROR: Out-of-Sequence Pair-Setup request!\n\n");
    responseTLV.add(kTLVType_State,tlvState+1);                     // set response STATE to requested state+1 (which should match the state that was expected by the controller)
    responseTLV.add(kTLVType_Error,tagError_Unknown);               // set Error=Unknown (there is no specific error type for out-of-sequence steps)
    tlvRespond(responseTLV);                                        // send response to client
    resetPairSetup();                                               // reset pairStatus to first step of unpaired accessory (M1)
    return(0);
  };
   
  switch(tlvState){                                         // valid and in-sequence Pair-Setup STATE received -- process request!  (HAP Section 5.6)

    case pairState_M1:{                                     // 'SRP Start Request'

      responseTLV.add(kTLVType_State,pairState_M2);                             // set State=<M2>

      auto itMethod=iosTLV.find(kTLVType_Method);

      if(iosTLV.len(itMethod)!=1 || itMethod->getVal()!=0){                     // error: "Pair Setup" method must always be 0 to indicate setup without MiFi Authentification (HAP Table 5-3)
        LOG0("\n*** ERROR: Pair 'Method' missing or not set to 0\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unavailable);                   // set Error=Unavailable
        tlvRespond(responseTLV);                                                // send response to client
        resetPairSetup();
        return(0);
      };

      pairClient=this;                                                             // claim ownership of the active Pair-Setup session
      pairSessionStartMs=millis();

      if(pairSrp!=NULL){                                                           // delete any stale SRP instance before creating new one
        delete pairSrp;
        pairSrp=NULL;
      }
      pairSrp=new SRP6A;                                                           // create instance of SRP to persist until Pairing-Setup M5 completes
        
      TempBuffer<Verification> verifyData;                                          // retrieve verification data (should already be stored in NVS)
      size_t len=verifyData.len();
      if(nvs_get_blob(domusKit.srpNVS,"VERIFYDATA",verifyData,&len)!=ESP_OK || len!=verifyData.len()){
        LOG0("\n*** ERROR: Invalid or missing Pair-Setup verification data\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        resetPairSetup();
        return(0);
      }

      auto itPublicKey=responseTLV.add(kTLVType_PublicKey,384,NULL);                // create blank PublicKey TLV with space for 384 bytes
      responseTLV.add(kTLVType_Salt,16,verifyData.get()->salt);                     // write Salt from verification data into TLV
      
      pairSrp->createPublicKey(verifyData,*itPublicKey);                            // create accessory Public Key from stored verification data and write result into PublicKey TLV
      
      tlvRespond(responseTLV);                                                      // send response to client
      pairStatus=pairState_M3;                                                      // set next expected pair-state request from client
      pairSessionStartMs=millis();
      return(1);
    } 
    break;

    case pairState_M3:{                                     // 'SRP Verify Request'

      responseTLV.add(kTLVType_State,pairState_M4);                     // set State=<M4>

      if(pairSrp==NULL){
        LOG0("\n*** ERROR: No active SRP session for Pair-Setup M3\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        resetPairSetup();
        return(0);
      }

      auto itPublicKey=iosTLV.find(kTLVType_PublicKey);
      auto itClientProof=iosTLV.find(kTLVType_Proof);

      if(iosTLV.len(itPublicKey)<=0 || iosTLV.len(itPublicKey)>384 || iosTLV.len(itClientProof)!=64){
        LOG0("\n*** ERROR: One or both of the required 'PublicKey' and 'Proof' TLV records for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);               // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                                        // send response to client
        resetPairSetup();
        return(0);
      };

      if(!pairSrp->createSessionKey(*itPublicKey,itPublicKey->getLen())){    // create session key, K, from client Public Key, A
        LOG0("\n*** ERROR: Invalid `PublicKey`\n\n");
        recordPairSetupFailure();
        responseTLV.add(kTLVType_Error,tagError_Authentication);              // set Error=Authentication
        tlvRespond(responseTLV);                                              // send response to client
        resetPairSetup();
        return(0);        
      }

      if(!pairSrp->verifyClientProof(*itClientProof)){                       // verify client Proof, M1
        LOG0("\n*** ERROR: SRP Proof Verification Failed\n\n");
        recordPairSetupFailure();
        responseTLV.add(kTLVType_Error,tagError_Authentication);              // set Error=Authentication
        tlvRespond(responseTLV);                                              // send response to client
        resetPairSetup();
        return(0);        
      };

      auto itAccProof=responseTLV.add(kTLVType_Proof,64,NULL);                // create blank accessory Proof TLV with space for 64 bytes

      pairSrp->createAccProof(*itAccProof);                                   // M1 has been successully verified; now create accessory Proof M2

      tlvRespond(responseTLV);                                                // send response to client
      pairStatus=pairState_M5;                                                // set next expected pair-state request from client
      pairSessionStartMs=millis();
     
      return(1);        
    }
    break;
    
    case pairState_M5:{                                     // 'Exchange Request'

      responseTLV.add(kTLVType_State,pairState_M6);                     // set State=<M6>

      if(pairSrp==NULL){
        LOG0("\n*** ERROR: No active SRP session for Pair-Setup M5\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        resetPairSetup();
        return(0);
      }

      auto itEncryptedData=iosTLV.find(kTLVType_EncryptedData);

      if(iosTLV.len(itEncryptedData)<=crypto_aead_chacha20poly1305_IETF_ABYTES){            
        LOG0("\n*** ERROR: Required 'EncryptedData' TLV record for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);               // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                                        // send response to client
        resetPairSetup();
        return(0);
      };

      // THIS NEXT STEP IS MISSING FROM HAP DOCUMENTATION!
      //
      // Must FIRST use HKDF to create a Session Key from the SRP Shared Secret for use in subsequent ChaCha20-Poly1305 decryption
      // of the encrypted data TLV (HAP Sections 5.6.5.2 and 5.6.6.1).
      //
      // Note the SALT and INFO text fields used by HKDF to create this Session Key are NOT the same as those for creating iosDeviceX.
      // The iosDeviceX HKDF calculations are separate and will be performed further below with the SALT and INFO as specified in the HAP docs.

      createHKDF(temp.sessionKey,pairSrp->K,64,"Pair-Setup-Encrypt-Salt","Pair-Setup-Encrypt-Info");           // create SessionKey

      LOG2("------- DECRYPTING SUB-TLVS -------\n");
      
      // use SessionKey to decrypt encryptedData TLV with padded nonce="PS-Msg05"
                                  
      TempBuffer<uint8_t> decrypted(itEncryptedData->getLen()-crypto_aead_chacha20poly1305_IETF_ABYTES);  // temporary storage for decrypted data
       
      if(crypto_aead_chacha20poly1305_ietf_decrypt(decrypted, NULL, NULL, *itEncryptedData, itEncryptedData->getLen(), NULL, 0, (unsigned char *)"\x00\x00\x00\x00PS-Msg05", temp.sessionKey)==-1){          
        LOG0("\n*** ERROR: Exchange-Request Authentication Failed\n\n");
        recordPairSetupFailure();
        responseTLV.add(kTLVType_Error,tagError_Authentication);        // set Error=Authentication
        tlvRespond(responseTLV);                                        // send response to client
        resetPairSetup();
        return(0);        
      }

      subTLV.unpack(decrypted,decrypted.len());                         // unpack TLV      
      if(domusKit.getLogLevel()>1)
        subTLV.print();                                                 // print decrypted TLV data
      
      LOG2("---------- END SUB-TLVS! ----------\n");

      auto itIdentifier=subTLV.find(kTLVType_Identifier);
      auto itSignature=subTLV.find(kTLVType_Signature);
      auto itPublicKey=subTLV.find(kTLVType_PublicKey);

      if(subTLV.len(itIdentifier)!=hap_controller_IDBYTES || subTLV.len(itSignature)!=crypto_sign_BYTES || subTLV.len(itPublicKey)!=crypto_sign_PUBLICKEYBYTES){ 
        LOG0("\n*** ERROR: One or more of required 'Identifier,' 'PublicKey,' and 'Signature' TLV records for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);               // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                                        // send response to client
        resetPairSetup();
        return(0);
      };

      // Next, verify the authenticity of the TLV Records using the Signature provided by the Client.
      // But the Client does not send the entire message that was used to generate the Signature.
      // Rather, it purposely does not transmit "iosDeviceX", which is derived from the SRP Shared Secret that only the Client and this Server know.
      // Note that the SALT and INFO text fields now match those in HAP Section 5.6.6.1

      TempBuffer<uint8_t> iosDeviceX(32);
      createHKDF(iosDeviceX,pairSrp->K,64,"Pair-Setup-Controller-Sign-Salt","Pair-Setup-Controller-Sign-Info");   // derive iosDeviceX (32 bytes) from SRP Shared Secret using HKDF

      // Concatenate iosDeviceX, IOS ID, and IOS PublicKey into iosDeviceInfo
      
      TempBuffer<uint8_t> iosDeviceInfo(iosDeviceX,iosDeviceX.len(),(uint8_t *)(*itIdentifier),itIdentifier->getLen(),(uint8_t *)(*itPublicKey),itPublicKey->getLen(),NULL);

      if(crypto_sign_verify_detached(*itSignature, iosDeviceInfo, iosDeviceInfo.len(), *itPublicKey) != 0){      // verify signature of iosDeviceInfo using iosDeviceLTPK   
        LOG0("\n*** ERROR: LPTK Signature Verification Failed\n\n");
        recordPairSetupFailure();
        responseTLV.add(kTLVType_Error,tagError_Authentication);        // set Error=Authentication
        tlvRespond(responseTLV);                                        // send response to client
        resetPairSetup();
        return(0);                
      }

      tagError err=addController(*itIdentifier,*itPublicKey,true);       // save Pairing ID and LTPK for this Controller with admin privileges
      if(err!=tagError_None){
        responseTLV.add(kTLVType_Error,err);
        tlvRespond(responseTLV);
        resetPairSetup();
        return(0);
      }

      // Now perform the above steps in reverse to securely transmit the AccessoryLTPK to the Controller (HAP Section 5.6.6.2)

      TempBuffer<uint8_t> accessoryX(32);
      createHKDF(accessoryX,pairSrp->K,64,"Pair-Setup-Accessory-Sign-Salt","Pair-Setup-Accessory-Sign-Info");     // derive accessoryX from SRP Shared Secret using HKDF
      
      // Concatenate accessoryX, Accessory ID, and Accessory PublicKey into accessoryInfo

      TempBuffer<uint8_t> accessoryInfo(accessoryX,accessoryX.len(),accessory.ID,hap_accessory_IDBYTES,accessory.LTPK,crypto_sign_PUBLICKEYBYTES,NULL);

      subTLV.clear();                                                                            // clear existing SUBTLV records

      itSignature=subTLV.add(kTLVType_Signature,64,NULL);                                        // create blank Signature TLV with space for 64 bytes

      crypto_sign_detached(*itSignature,NULL,accessoryInfo,accessoryInfo.len(),accessory.LTSK);  // produce signature of accessoryInfo using AccessoryLTSK (Ed25519 long-term secret key)

      subTLV.add(kTLVType_Identifier,hap_accessory_IDBYTES,accessory.ID);                        // set Identifier TLV record as accessoryPairingID
      subTLV.add(kTLVType_PublicKey,crypto_sign_PUBLICKEYBYTES,accessory.LTPK);                  // set PublicKey TLV record as accessoryLTPK

      LOG2("------- ENCRYPTING SUB-TLVS -------\n");

      if(domusKit.getLogLevel()>1)
        subTLV.print();

      TempBuffer<uint8_t> subPack(subTLV.pack_size());                                           // create sub-TLV by packing Identifier, PublicKey and Signature TLV records together
      subTLV.pack(subPack);      

      // Encrypt the subTLV data using the same SRP Session Key as above with ChaCha20-Poly1305

      itEncryptedData=responseTLV.add(kTLVType_EncryptedData,subPack.len()+crypto_aead_chacha20poly1305_IETF_ABYTES,NULL);     //create blank EncryptedData TLV with space for subTLV + Authentication Tag

      crypto_aead_chacha20poly1305_ietf_encrypt(*itEncryptedData,NULL,subPack,subPack.len(),NULL,0,NULL,(unsigned char *)"\x00\x00\x00\x00PS-Msg06",temp.sessionKey);
                                                   
      LOG2("---------- END SUB-TLVS! ----------\n");
      
      tlvRespond(responseTLV);                              // send response to client

      pairFailCount=0;                                      // successful pairing clears brute-force backoff
      pairCooldownUntilMs=0;

      resetPairSetup();                                     // delete SRP and reset Pair-Setup state

      if(domusKit.additionalPairing && domusKit.additionalPairingAutoClose)
        domusKit.additionalPairing=false;                   // close optional additional Pair-Setup window
      domusKit.updatePairingMDNS();                         // broadcast updated pairing status
      
      LOG1("\n*** ACCESSORY PAIRED! ***\n");

      domusKit.setStatus(HS_PAIRED);
            
      if(domusKit.pairCallback)                             // if set, invoke user-defined Pairing Callback to indicate device has been paired
        domusKit.pairCallback(true);
      
      return(1);        
    }       
    break;

  } // switch

  return(1);

} // postPairSetup

//////////////////////////////////////

int HAPClient::postPairVerifyURL(uint8_t *content, size_t len){

  HAPTLV iosTLV;
  HAPTLV responseTLV;
  HAPTLV subTLV;

  iosTLV.unpack(content,len);
  if(domusKit.getLogLevel()>1)
    iosTLV.print();
  LOG2("------------ END TLVS! ------------\n");

  LOG1("In Pair Verify #%d (%s)...",clientNumber,client.remoteIP().toString().c_str());
  
  auto itState=iosTLV.find(kTLVType_State);

  if(iosTLV.len(itState)!=1){                                   // missing STATE TLV
    LOG0("\n*** ERROR: Missing or invalid 'State' TLV\n\n");
    badRequestError();                                          // return with 400 error, which closes connection      
    return(0);
  }

  int tlvState=itState->getVal();

  if(!nAdminControllers()){                             // error: Device not yet paired - we should not be receiving any requests for Pair-Verify!
    LOG0("\n*** ERROR: Device not yet paired!\n\n");
    responseTLV.add(kTLVType_State,tlvState+1);         // set response STATE to requested state+1 (which should match the state that was expected by the controller)
    responseTLV.add(kTLVType_Error,tagError_Unknown);   // set Error=Unknown
    tlvRespond(responseTLV);                            // send response to client
    return(0);
  };

  LOG1("Found <M%d>\n",tlvState);          // unlike pair-setup, out-of-sequencing can be handled gracefully for pair-verify (HAP requirement). No need to keep track of pairStatus

  switch(tlvState){                        // Pair-Verify STATE received -- process request!  (HAP Section 5.7)

    case pairState_M1:{                    // 'Verify Start Request'

      auto itPublicKey=iosTLV.find(kTLVType_PublicKey);

      if(iosTLV.len(itPublicKey)!=crypto_box_PUBLICKEYBYTES){            
        LOG0("\n*** ERROR: Required 'PublicKey' TLV record for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_State,pairState_M2);        // set State=<M2>
        responseTLV.add(kTLVType_Error,tagError_Unknown);    // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                             // send response to client
        return(0);        
      }

      TempBuffer<uint8_t> secretCurveKey(crypto_box_SECRETKEYBYTES);                // temporary space - used only in this block     
      crypto_box_keypair(temp.publicCurveKey,secretCurveKey);                       // generate Accessory's random Curve25519 Public/Secret Key Pair

      memcpy(temp.iosCurveKey,*itPublicKey,crypto_box_PUBLICKEYBYTES);              // save Controller's Curve25519 Public Key
            
      // concatenate Accessory's Curve25519 Public Key, Accessory's Pairing ID, and Controller's Curve25519 Public Key into accessoryInfo
      
      TempBuffer<uint8_t> accessoryInfo(temp.publicCurveKey,crypto_box_PUBLICKEYBYTES,accessory.ID,hap_accessory_IDBYTES,temp.iosCurveKey,crypto_box_PUBLICKEYBYTES,NULL);

      subTLV.add(kTLVType_Identifier,hap_accessory_IDBYTES,accessory.ID);                         // set Identifier subTLV record as Accessory's Pairing ID
      auto itSignature=subTLV.add(kTLVType_Signature,crypto_sign_BYTES,NULL);                     // create blank Signature subTLV
      crypto_sign_detached(*itSignature,NULL,accessoryInfo,accessoryInfo.len(),accessory.LTSK);   // produce Signature of accessoryInfo using Accessory's LTSK

      LOG2("------- ENCRYPTING SUB-TLVS -------\n");

      if(domusKit.getLogLevel()>1)
        subTLV.print();

      TempBuffer<uint8_t> subPack(subTLV.pack_size());                                                    // create sub-TLV by packing Identifier and Signature TLV records together
      subTLV.pack(subPack);                                

      if(crypto_scalarmult_curve25519(temp.sharedCurveKey,secretCurveKey,temp.iosCurveKey)!=0){             // reject low-order Curve25519 public keys
        LOG0("\n*** ERROR: Invalid Curve25519 PublicKey\n\n");
        responseTLV.add(kTLVType_State,pairState_M2);
        responseTLV.add(kTLVType_Error,tagError_Authentication);
        tlvRespond(responseTLV);
        return(0);
      }

      createHKDF(temp.sessionKey,temp.sharedCurveKey,crypto_box_PUBLICKEYBYTES,"Pair-Verify-Encrypt-Salt","Pair-Verify-Encrypt-Info");   // create Session Curve25519 Key from Shared-Secret Curve25519 Key using HKDF-SHA-512  

      auto itEncryptedData=responseTLV.add(kTLVType_EncryptedData,subPack.len()+crypto_aead_chacha20poly1305_IETF_ABYTES,NULL);                                         // create blank EncryptedData subTLV
      crypto_aead_chacha20poly1305_ietf_encrypt(*itEncryptedData,NULL,subPack,subPack.len(),NULL,0,NULL,(unsigned char *)"\x00\x00\x00\x00PV-Msg02",temp.sessionKey);   // encrypt data with Session Curve25519 Key and padded nonce="PV-Msg02"
                                            
      LOG2("---------- END SUB-TLVS! ----------\n");
      
      responseTLV.add(kTLVType_State,pairState_M2);                                        // set State=<M2>
      responseTLV.add(kTLVType_PublicKey,crypto_box_PUBLICKEYBYTES,temp.publicCurveKey);        // set PublicKey to Accessory's Curve25519 Public Key
    
      tlvRespond(responseTLV);                                      // send response to client  
    }
    break;  
   
    case pairState_M3:{                     // 'Verify Finish Request'

      auto itEncryptedData=iosTLV.find(kTLVType_EncryptedData);

      if(iosTLV.len(itEncryptedData)<=crypto_aead_chacha20poly1305_IETF_ABYTES){            
        LOG0("\n*** ERROR: Required 'EncryptedData' TLV record for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_State,pairState_M4);               // set State=<M4>
        responseTLV.add(kTLVType_Error,tagError_Unknown);           // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                                    // send response to client
        return(0);
      };

      LOG2("------- DECRYPTING SUB-TLVS -------\n");

      // use Session Curve25519 Key (from previous step) to decrypt encrypytedData TLV with padded nonce="PV-Msg03"

      TempBuffer<uint8_t> decrypted((*itEncryptedData).getLen()-crypto_aead_chacha20poly1305_IETF_ABYTES);        // temporary storage for decrypted data
      
      if(crypto_aead_chacha20poly1305_ietf_decrypt(decrypted, NULL, NULL, *itEncryptedData, itEncryptedData->getLen(), NULL, 0, (unsigned char *)"\x00\x00\x00\x00PV-Msg03", temp.sessionKey)==-1){          
        LOG0("\n*** ERROR: Verify Authentication Failed\n\n");
        responseTLV.add(kTLVType_State,pairState_M4);               // set State=<M4>
        responseTLV.add(kTLVType_Error,tagError_Authentication);    // set Error=Authentication
        tlvRespond(responseTLV);                                    // send response to client
        return(0);        
      }

      subTLV.unpack(decrypted,decrypted.len());                     // unpack TLV     
      if(domusKit.getLogLevel()>1)
        subTLV.print();                                             // print decrypted TLV data
      
      LOG2("---------- END SUB-TLVS! ----------\n");

      auto itIdentifier=subTLV.find(kTLVType_Identifier);
      auto itSignature=subTLV.find(kTLVType_Signature);

      if(subTLV.len(itIdentifier)!=hap_controller_IDBYTES || subTLV.len(itSignature)!=crypto_sign_BYTES){ 
        LOG0("\n*** ERROR: One or more of required 'Identifier,' and 'Signature' TLV records for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_State,pairState_M4);               // set State=<M4>
        responseTLV.add(kTLVType_Error,tagError_Unknown);           // set Error=Unknown (there is no specific error type for missing/bad TLV data)
        tlvRespond(responseTLV);                                    // send response to client
        return(0);
      }

      Controller *tPair;                                            // temporary pointer to Controller
      
      if(!(tPair=findController(*itIdentifier))){
        LOG1("\n*** WARNING: Unrecognized Controller ID: %s\n\n",char2String(*itIdentifier,hap_controller_IDBYTES).c_str());
        responseTLV.add(kTLVType_State,pairState_M4);               // set State=<M4>
        responseTLV.add(kTLVType_Error,tagError_Authentication);    // set Error=Authentication
        tlvRespond(responseTLV);                                    // send response to client
        return(0);
      }

      LOG2("\n*** Verifying session with Controller ID: %s...\n",char2String(tPair->ID,hap_controller_IDBYTES).c_str());

      // concatenate Controller's Curve25519 Public Key (from previous step), Controller's Pairing ID, and Accessory's Curve25519 Public Key (from previous step) into iosDeviceInfo     

      TempBuffer<uint8_t> iosDeviceInfo(temp.iosCurveKey,crypto_box_PUBLICKEYBYTES,tPair->ID,hap_controller_IDBYTES,temp.publicCurveKey,crypto_box_PUBLICKEYBYTES,NULL);
      
      if(crypto_sign_verify_detached(*itSignature, iosDeviceInfo, iosDeviceInfo.len(), tPair->LTPK) != 0){         // verify signature of iosDeviceInfo using Controller's LTPK   
        LOG0("\n*** ERROR: LPTK Signature Verification Failed\n\n");
        responseTLV.add(kTLVType_State,pairState_M4);               // set State=<M4>
        responseTLV.add(kTLVType_Error,tagError_Authentication);    // set Error=Authentication
        tlvRespond(responseTLV);                                    // send response to client
        return(0);                
      }

      responseTLV.add(kTLVType_State,pairState_M4);                 // set State=<M4>
      tlvRespond(responseTLV);                                      // send response to client (unencrypted since cPair=NULL)

      cPair=tPair;        // save Controller for this connection slot - connection is now verified and should be encrypted going forward

      createHKDF(a2cKey,temp.sharedCurveKey,32,"Control-Salt","Control-Read-Encryption-Key");        // create AccessoryToControllerKey from (previously-saved) Shared-Secret Curve25519 Key (HAP Section 6.5.2)
      createHKDF(c2aKey,temp.sharedCurveKey,32,"Control-Salt","Control-Write-Encryption-Key");       // create ControllerToAccessoryKey from (previously-saved) Shared-Secret Curve25519 Key (HAP Section 6.5.2)
      
      a2cNonce.zero();         // reset Nonces for this session to zero
      c2aNonce.zero();

      LOG1("\n*** SESSION VERIFICATION COMPLETE for CLIENT #%d (%s) ***\n",clientNumber,client.remoteIP().toString().c_str());
    }
    break;
  
  } // switch

  return(1);
  
} // postPairVerify

//////////////////////////////////////

int HAPClient::postPairingsURL(uint8_t *content, size_t len){

  if(!cPair){                       // unverified, unencrypted session
    unauthorizedError();
    return(0);
  }

  HAPTLV iosTLV;
  HAPTLV responseTLV;

  iosTLV.unpack(content,len);
  if(domusKit.getLogLevel()>1)
    iosTLV.print();
  LOG2("------------ END TLVS! ------------\n");

  LOG1("In Post Pairings #%d (%s)...",clientNumber,client.remoteIP().toString().c_str());
  
  auto itState=iosTLV.find(kTLVType_State);
  auto itMethod=iosTLV.find(kTLVType_Method);
    
  if(iosTLV.len(itState)!=1 || itState->getVal()!=1){           // missing STATE TLV
    LOG0("\n*** ERROR: Parirings 'State' is either missing or not set to <M1>\n\n");
    badRequestError();                                          // return with 400 error, which closes connection      
    return(0);
  }

  if(iosTLV.len(itMethod)!=1){                                  // missing METHOD TLV
    LOG0("\n*** ERROR: Missing or invalid 'Method' TLV\n\n");
    badRequestError();                                          // return with 400 error, which closes connection      
    return(0);
  }

  int tlvMethod=itMethod->getVal();

  responseTLV.add(kTLVType_State,pairState_M2);                 // all responses include State=M2
  
  switch(tlvMethod){                        // List-Pairings received -- process request!  (HAP Sections 5.10-5.12)

    case 3: {
      LOG1("Add...\n");

      auto itIdentifier=iosTLV.find(kTLVType_Identifier);
      auto itPublicKey=iosTLV.find(kTLVType_PublicKey);
      auto itPermissions=iosTLV.find(kTLVType_Permissions);
      
      if(iosTLV.len(itIdentifier)!=hap_controller_IDBYTES || iosTLV.len(itPublicKey)!=crypto_sign_PUBLICKEYBYTES || iosTLV.len(itPermissions)!=1){            
        LOG0("\n*** ERROR: One or more of required 'Identifier,' 'PublicKey,' and 'Permissions' TLV records for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        return(0);
      }

      uint8_t perm=itPermissions->getVal();
      if(perm>1){
        LOG0("\n*** ERROR: Invalid 'Permissions' value: %d\n\n",perm);
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        return(0);
      }
      
      if(!cPair->admin){
        LOG0("\n*** ERROR: Controller making request does not have admin privileges to add/update other Controllers\n\n");
        responseTLV.add(kTLVType_Error,tagError_Authentication);
        tlvRespond(responseTLV);
        return(0);
      } 
             
      tagError err=addController(*itIdentifier,*itPublicKey,perm);
      if(err!=tagError_None)
        responseTLV.add(kTLVType_Error,err);
      
      tlvRespond(responseTLV);
      return(1);
    }
    break;

    case 4: {
      LOG1("Remove...\n");

      auto itIdentifier=iosTLV.find(kTLVType_Identifier);

      if(iosTLV.len(itIdentifier)!=hap_controller_IDBYTES){            
        LOG0("\n*** ERROR: Required 'Identifier' TLV record for this step is bad or missing\n\n");
        responseTLV.add(kTLVType_Error,tagError_Unknown);
        tlvRespond(responseTLV);
        return(0);
      }
      
      if(!cPair->admin){
        LOG0("\n*** ERROR: Controller making request does not have admin privileges to remove Controllers\n\n");
        responseTLV.add(kTLVType_Error,tagError_Authentication);
        tlvRespond(responseTLV);
        return(0);
      }
      
      tlvRespond(responseTLV);           // must send response before removing Controller     
      removeController(*itIdentifier);
      
      return(1);
    } 
    break;
      
    case 5: {
      LOG1("List...\n");

      if(!cPair->admin){
        LOG0("\n*** ERROR: Controller making request does not have admin privileges to remove Controllers\n\n");
        responseTLV.add(kTLVType_Error,tagError_Authentication);
        tlvRespond(responseTLV);
        return(0);
      }      

      boolean addSeparator=false;
      
      for(auto it=controllerList.begin();it!=controllerList.end();it++){
        if((*it).allocated){
          if(addSeparator)         
            responseTLV.add(kTLVType_Separator);                                        
          responseTLV.add(kTLVType_Permissions,(*it).admin);      
          responseTLV.add(kTLVType_Identifier,hap_controller_IDBYTES,(*it).ID);
          responseTLV.add(kTLVType_PublicKey,crypto_sign_PUBLICKEYBYTES,(*it).LTPK);
          addSeparator=true;
        }
      }

      tlvRespond(responseTLV);
      return(1);
    }
    break;

    default: {
      LOG0("\n*** ERROR: Undefined List-Pairings Method: %d.  Must be 3, 4, or 5\n\n",tlvMethod);
      badRequestError();                                    // return with 400 error, which closes connection      
      return(0);
    }
  } // switch
  
  return(1);
}

//////////////////////////////////////

int HAPClient::getAccessoriesURL(){

  if(!cPair){                       // unverified, unencrypted session
    unauthorizedError();
    return(0);
  }

  LOG1("In Get Accessories #%d (%s)...\n",clientNumber,client.remoteIP().toString().c_str());

  domusKit.printfAttributes();
  size_t nBytes=hapOut.getSize();
  hapOut.flush();

  LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",client.remoteIP().toString().c_str());

  hapOut.setLogLevel(2).setHapClient(this);    
  hapOut << "HTTP/1.1 200 OK\r\nContent-Type: application/hap+json\r\nContent-Length: " << nBytes << "\r\n\r\n";
  domusKit.printfAttributes();
  hapOut.flush();

  LOG2("\n-------- SENT ENCRYPTED! --------\n");
         
  return(1);
  
} // getAccessories

//////////////////////////////////////

int HAPClient::getCharacteristicsURL(char *urlBuf){

  if(!cPair){                       // unverified, unencrypted session
    unauthorizedError();
    return(0);
  }

  LOG1("In Get Characteristics #%d (%s)...\n",clientNumber,client.remoteIP().toString().c_str());

  if(domusKit.getCharacteristicsCallback)
    domusKit.getCharacteristicsCallback(urlBuf);

  int len=strlen(urlBuf);           // determine number of IDs specified by counting commas in URL
  int numIDs=1;
  for(int i=0;i<len;i++)
    if(urlBuf[i]==',')
      numIDs++;

  if(numIDs>256){                   // reject malicious oversized ID lists
    badRequestError();
    LOG0("\n*** ERROR: Too many Characteristic IDs requested (%d > 256)\n\n",numIDs);
    return(0);
  }
  
  TempBuffer<char *> ids(numIDs);   // reserve space for number of IDs found
  int flags=GET_VALUE|GET_AID;      // flags indicating which characteristic fields to include in response (HAP Table 6-13)
  numIDs=0;                         // reset number of IDs found

  char *lastSpace=strchr(urlBuf,' ');
  if(lastSpace)
    lastSpace[0]='\0';
    
  char *p1;
  while(char *t1=strtok_r(urlBuf,"&",&p1)){      // parse request into major tokens
    urlBuf=NULL;

    if(!strcmp(t1,"meta=1")){
      flags|=GET_META;
    } else 
    if(!strcmp(t1,"perms=1")){
      flags|=GET_PERMS;
    } else 
    if(!strcmp(t1,"type=1")){
      flags|=GET_TYPE;
    } else 
    if(!strcmp(t1,"ev=1")){
      flags|=GET_EV;
    } else
    if(!strncmp(t1,"id=",3)){   
      t1+=3;
      char *p2;
      while(char *t2=strtok_r(t1,",",&p2)){      // parse IDs
        t1=NULL;
        ids[numIDs++]=t2;
      }
    }
  } // parse URL

  if(!numIDs)           // could not find any IDs
    return(0);

  LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",client.remoteIP().toString().c_str());

  boolean statusFlag=domusKit.printfAttributes(ids,numIDs,flags);     // get statusFlag returned to use below
  size_t nBytes=hapOut.getSize();
  hapOut.flush();

  hapOut.setLogLevel(2).setHapClient(this);
  hapOut << "HTTP/1.1 " << (!statusFlag?"200 OK":"207 Multi-Status") << "\r\nContent-Type: application/hap+json\r\nContent-Length: " << nBytes << "\r\n\r\n";
  domusKit.printfAttributes(ids,numIDs,flags);
  hapOut.flush();

  LOG2("\n-------- SENT ENCRYPTED! --------\n");
        
  return(1);
}

//////////////////////////////////////

int HAPClient::putCharacteristicsURL(char *json){

  if(!cPair){                       // unverified, unencrypted session
    unauthorizedError();
    return(0);
  }

  LOG1("In Put Characteristics #%d (%s)...\n",clientNumber,client.remoteIP().toString().c_str());

  SpanBufVec pVec;
   
  if(!domusKit.updateCharacteristics(json, pVec))         // perform update and check for success
    return(0);                                            // return if failed to update (error message will have been printed in update)

  boolean multiCast=false;
  for(auto it=pVec.begin();it!=pVec.end() && !multiCast;it++)   // for each characteristic, check if any status is either NOT OKAY, or if WRITE-RESPONSE is requested
    if((*it).status!=StatusCode::OK || (*it).wr)                // if so, must use multicast response
      multiCast=true;    

  LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",client.remoteIP().toString().c_str());

  if(!multiCast){                                         // JSON object has no content

    hapOut.setLogLevel(2).setHapClient(this);    
    hapOut << "HTTP/1.1 204 No Content\r\n\r\n";
    hapOut.flush();
        
  } else {                                                // multicast response is required

    domusKit.printfAttributes(pVec);
    size_t nBytes=hapOut.getSize();
    hapOut.flush();
  
    hapOut.setLogLevel(2).setHapClient(this);
    hapOut << "HTTP/1.1 207 Multi-Status\r\nContent-Type: application/hap+json\r\nContent-Length: " << nBytes << "\r\n\r\n";
    domusKit.printfAttributes(pVec);
    hapOut.flush(); 
  }

  LOG2("\n-------- SENT ENCRYPTED! --------\n");

  // Create and send Event Notifications if needed

  eventNotify(pVec,this);                                 // transmit EVENT Notification for objects, except DO NOT notify client making request
    
  return(1);
}

//////////////////////////////////////

int HAPClient::putPrepareURL(char *json){

  if(!cPair){                       // unverified, unencrypted session
    unauthorizedError();
    return(0);
  }

  LOG1("In Put Prepare #%d (%s)...\n",clientNumber,client.remoteIP().toString().c_str());

  char ttlToken[]="\"ttl\":";
  char pidToken[]="\"pid\":";
  
  char *cBuf;
  uint32_t ttl=0;
  uint64_t pid=0;
   
  if((cBuf=strstr(json,ttlToken)))
    sscanf(cBuf+strlen(ttlToken),"%lu",&ttl);

  if((cBuf=strstr(json,pidToken)))
    sscanf(cBuf+strlen(pidToken),"%llu",&pid);

  StatusCode status=StatusCode::OK;

  if(ttl>0 && pid>0){                           // found required elements
    domusKit.TimedWrites[pid]=ttl+millis();     // store this pid/alarmTime combination
  } else {                                      // problems parsing request
    status=StatusCode::InvalidValue;
  }

  LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",client.remoteIP().toString().c_str());

  hapOut << "{\"status\":" << (int)status << "}";
  size_t nBytes=hapOut.getSize();
  hapOut.flush();

  hapOut.setLogLevel(2).setHapClient(this);    
  hapOut << "HTTP/1.1 200 OK\r\nContent-Type: application/hap+json\r\nContent-Length: " << nBytes << "\r\n\r\n";
  hapOut << "{\"status\":" << (int)status << "}";
  hapOut.flush();

  LOG2("\n-------- SENT ENCRYPTED! --------\n");
         
  return(1);
}

//////////////////////////////////////

#if DK_ENABLE_WEBLOG
void HAPClient::getStatusURL(HAPClient *hapClient, void (*callBack)(const char *, void *), void *user_data, int refreshTime){

  std::shared_lock readLock(domusKit.webLog.mux);        // wait for mux to be unlocked, or already locked non-exclusively, and then lock *non-exclusively* to prevent writing in vLog

  char clocktime[33];

  if(domusKit.webLog.timeInit){
    struct tm timeinfo;
    getLocalTime(&timeinfo,10);
    strftime(clocktime,sizeof(clocktime),"%c",&timeinfo);
  } else {
    sprintf(clocktime,"Unknown");        
  }

  char uptime[32];
  int seconds=esp_timer_get_time()/1e6;
  int secs=seconds%60;
  int mins=(seconds/=60)%60;
  int hours=(seconds/=60)%24;
  int days=(seconds/=24);
    
  sprintf(uptime,"%d:%02d:%02d:%02d",days,hours,mins,secs);

  if(hapClient)
    LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",hapClient->client.remoteIP().toString().c_str());
    
  hapOut.setHapClient(hapClient).setLogLevel(2).setCallback(callBack).setCallbackUserData(user_data);

  if(!callBack){
    hapOut << "HTTP/1.1 200 OK\r\nContent-type: text/html; charset=utf-8\r\n";
    if(refreshTime>0)
      hapOut << "Refresh: " << refreshTime << "\r\n";
    hapOut << "\r\n";
  }
    
  hapOut << "<html><head><meta charset=\"utf-8\"><title>" << Utils::escapeHTML(domusKit.displayName).c_str() << "</title>\n";

  if(domusKit.webLog.faviconURL)
    hapOut << "<link rel=\"icon\" href=\"" << domusKit.webLog.faviconURL << "\" type=\"image/png\" />\n";
    
  if(domusKit.webLog.cssIsURI){
    if(domusKit.webLog.css.length()>0)
      hapOut << "<link rel=\"stylesheet\" href=\"" << Utils::escapeHTML(domusKit.webLog.css.c_str()).c_str() << "\" type=\"text/css\" />\n";
    hapOut << "</head>\n";
  } else {
    hapOut << "<style>body {background-color:lightblue;} th, td {padding-right: 10px; padding-left: 10px; border:1px solid black;}" << domusKit.webLog.css.c_str() << "</style></head>\n";
  }
  hapOut << "<body class=\"body bod1\"><h2>" << Utils::escapeHTML(domusKit.displayName).c_str() << "</h2>\n";
  
  hapOut << "<table class=\"infoTable tab1\">\n";
  hapOut << "<tr><td>Up Time:</td><td>" << uptime << "</td></tr>\n";
  hapOut << "<tr><td>Current Time:</td><td>" << clocktime << "</td></tr>\n";
  hapOut << "<tr><td>Boot Time:</td><td>" << Utils::escapeHTML(domusKit.webLog.bootTime).c_str() << "</td></tr>\n";
  hapOut << "<tr><td>Reset Reason:</td><td>" << Utils::resetReason() << " (" << esp_reset_reason() << ")</td></tr>\n";

  if(domusKit.compileTime)
    hapOut << "<tr><td>Compile Time:</td><td>" << domusKit.compileTime << "</td></tr>\n";

  boolean ethernet=false;
#if DK_ENABLE_ETHERNET
  ethernet=domusKit.ethernetEnabled;
#endif
  if(!ethernet){
    hapOut << "<tr><td>WiFi Disconnects:</td><td>" << domusKit.connected/2 << "</td></tr>\n";
    hapOut << "<tr><td>WiFi Signal:</td><td>" << (WiFi.getBand()==1?"2.4 GHz @ ":"5.0 GHz @ ") << (int)WiFi.RSSI() << " dBm</td></tr>\n";
    if(domusKit.bssidNames.count(WiFi.BSSIDstr().c_str()))
      hapOut << "<tr><td>BSSID:</td><td>" << WiFi.BSSIDstr().c_str() << " \"" << Utils::escapeHTML(domusKit.bssidNames[WiFi.BSSIDstr().c_str()].c_str()).c_str() << "\"" << "</td></tr>\n";
    else
      hapOut << "<tr><td>BSSID:</td><td>" << WiFi.BSSIDstr().c_str() << "</td></tr>\n";
    hapOut << "<tr><td>WiFi Local IPv4:</td><td>" << WiFi.localIP().toString().c_str() << "</td></tr>\n";
    hapOut << "<tr><td>WiFi Local IPv6:</td><td>" << domusKit.getUniqueLocalIPv6(WiFi).toString().c_str() << "</td></tr>\n";
    hapOut << "<tr><td>WiFi Gateway:</td><td>" << WiFi.gatewayIP().toString().c_str() << "</td></tr>\n";
  }
#if DK_ENABLE_ETHERNET
  else {
    hapOut << "<tr><td>Ethernet Disconnects:</td><td>" << domusKit.connected/2 << "</td></tr>\n";
    hapOut << "<tr><td>Ethernet Local IPv4:</td><td>" << ETH.localIP().toString().c_str() << "</td></tr>\n";    
    hapOut << "<tr><td>Ethernet Local IPv6:</td><td>" << domusKit.getUniqueLocalIPv6(ETH).toString().c_str() << "</td></tr>\n";
    hapOut << "<tr><td>Ethernet Gateway:</td><td>" << ETH.gatewayIP().toString().c_str() << "</td></tr>\n";    
  }
#endif
  
  hapOut << "<tr><td>ESP32 Board:</td><td>" << ARDUINO_BOARD << "</td></tr>\n";
  hapOut << "<tr><td>Arduino-ESP Version:</td><td>" << ARDUINO_ESP_VERSION << "</td></tr>\n";
  hapOut << "<tr><td>ESP-IDF Version:</td><td>" << ESP_IDF_VERSION_MAJOR << "." << ESP_IDF_VERSION_MINOR << "." << ESP_IDF_VERSION_PATCH << "</td></tr>\n";
  hapOut << "<tr><td>DomusKit Version:</td><td>" << DOMUSKIT_VERSION << "</td></tr>\n";
  hapOut << "<tr><td>Sketch Version:</td><td>" << Utils::escapeHTML(domusKit.getSketchVersion()).c_str() << "</td></tr>\n";
  hapOut << "<tr><td>Sodium Version:</td><td>" << sodium_version_string() << " Lib " << sodium_library_version_major() << "." << sodium_library_version_minor() << "</td></tr>\n"; 

  #if MBEDTLS_VERSION_MAJOR < 4
    char mbtlsv[64];
    mbedtls_version_get_string_full(mbtlsv);
    hapOut << "<tr><td>MbedTLS Version:</td><td>" << mbtlsv << "</td></tr>\n";
  #else
    hapOut << "<tr><td>MbedTLS Version:</td><td>" << mbedtls_version_get_string_full() << "</td></tr>\n";
  #endif

  auto [ stat, statTime] = domusKit.getStatus();
  hapOut << "<tr><td>HomeKit Status:</td><td>" << domusKit.statusString(stat) << "</td></tr>\n";
  hapOut << "<tr><td>Status Duration:</td><td>" << statTime << " sec</td></tr>\n";
  hapOut << "<tr><td>Max Log Entries:</td><td>" << domusKit.webLog.maxEntries << "</td></tr>\n";

  if(domusKit.weblogCallback){
    String usrString;
    readLock.unlock();
    domusKit.weblogCallback(usrString); // Callback to add user-defined html in top table.
    readLock.lock();
    hapOut << usrString.c_str();    
  }
    
  hapOut << "</table>\n";
  hapOut << "<p></p>";

  hapOut << "<table class=\"clientTable tab2\"><tr><th>Client #</th><th>IP Address</th><th>Controller</th></tr>\n";
  for(auto it=domusKit.hapList.begin(); it!=domusKit.hapList.end(); ++it){
    hapOut << "<tr><td>" << (*it).clientNumber << "</td><td>" << (*it).client.remoteIP().toString().c_str() << "</td><td>";
    if((*it).cPair)          
      hapOut << HAPClient::char2String((*it).cPair->getID(),36).c_str() << ((*it).cPair->isAdmin()?"  (admin)":"(regular)");
    else
      hapOut << "N/A";
    hapOut << "</td></tr>\n";
  }
  hapOut << "</table>\n";
  hapOut << "<p></p>";
  
  if(domusKit.webLog.maxEntries>0){
    hapOut << "<table class=\"logTable tab2\"><tr><th>Entry</th><th>Up Time</th><th>Log Time</th><th>Client</th><th>Message</th></tr>\n";
    int lastIndex=domusKit.webLog.nEntries-domusKit.webLog.maxEntries;
    if(lastIndex<0)
      lastIndex=0;
    
    for(int i=domusKit.webLog.nEntries-1;i>=lastIndex;i--){
      int index=i%domusKit.webLog.maxEntries;
      seconds=domusKit.webLog.log[index].upTime/1e6;
      secs=seconds%60;
      mins=(seconds/=60)%60;
      hours=(seconds/=60)%24;
      days=(seconds/=24);   
      sprintf(uptime,"%d:%02d:%02d:%02d",days,hours,mins,secs);

      if(domusKit.webLog.log[index].clockTime.tm_year>0)
        strftime(clocktime,sizeof(clocktime),"%c",&domusKit.webLog.log[index].clockTime);
      else
        sprintf(clocktime,"Unknown");        
      
      hapOut << "<tr><td>" << i+1 << "</td><td>" << uptime << "</td><td>" << clocktime << "</td><td>" << Utils::escapeHTML(domusKit.webLog.log[index].clientIP).c_str() << "</td><td>" << Utils::escapeHTML(domusKit.webLog.log[index].message).c_str() << "</td></tr>\n";
    }
    hapOut << "</table>\n";
  }
 
  hapOut << "</body></html>\n";
  hapOut.flush();

  if(hapClient){
    hapClient->client.stop();
    delay(1);
    LOG2("------------ SENT! --------------\n");
  }
}

//////////////////////////////////////

void HAPClient::getStatusJSON(HAPClient *hapClient, void (*callBack)(const char *, void *), void *user_data){

  std::shared_lock readLock(domusKit.webLog.mux);

  uint64_t uptimeSec=esp_timer_get_time()/1000000ULL;

  if(hapClient)
    LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",hapClient->client.remoteIP().toString().c_str());

  hapOut.setHapClient(hapClient).setLogLevel(2).setCallback(callBack).setCallbackUserData(user_data);

  if(!callBack)
    hapOut << "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\n\r\n";

  auto [ stat, statTime] = domusKit.getStatus();
  int adminControllers=HAPClient::nAdminControllers();
  boolean paired=adminControllers>0;
  boolean additionalPairing=domusKit.getAdditionalPairing();
  boolean ethernet=false;
#if DK_ENABLE_ETHERNET
  ethernet=domusKit.ethernetEnabled;
#endif
  String ipStr, ipv6Str, bssidStr;
  int rssi;
#if DK_ENABLE_ETHERNET
  if(ethernet){
    ipStr=ETH.localIP().toString();
    ipv6Str=domusKit.getUniqueLocalIPv6(ETH).toString();
    bssidStr="";
    rssi=0;
  } else
#endif
  {
    ipStr=WiFi.localIP().toString();
    ipv6Str=domusKit.getUniqueLocalIPv6(WiFi).toString();
    bssidStr=WiFi.BSSIDstr();
    rssi=(int)WiFi.RSSI();
  }

  char idfVersion[24];
  sprintf(idfVersion,"%d.%d.%d",ESP_IDF_VERSION_MAJOR,ESP_IDF_VERSION_MINOR,ESP_IDF_VERSION_PATCH);

  hapOut << "{\"displayName\":\"" << Utils::escapeJSONString(domusKit.displayName).c_str() << "\"";
  hapOut << ",\"modelName\":\"" << Utils::escapeJSONString(domusKit.modelName).c_str() << "\"";
  hapOut << ",\"hostName\":\"" << Utils::escapeJSONString(domusKit.hostName).c_str() << "\"";
  hapOut << ",\"domusKitVersion\":\"" << Utils::escapeJSONString(DOMUSKIT_VERSION).c_str() << "\"";
  hapOut << ",\"sketchVersion\":\"" << Utils::escapeJSONString(domusKit.getSketchVersion()).c_str() << "\"";
  hapOut << ",\"arduinoEspVersion\":\"" << Utils::escapeJSONString(ARDUINO_ESP_VERSION).c_str() << "\"";
  hapOut << ",\"idfVersion\":\"" << Utils::escapeJSONString(idfVersion).c_str() << "\"";
  hapOut << ",\"board\":\"" << Utils::escapeJSONString(ARDUINO_BOARD).c_str() << "\"";
  hapOut << ",\"uptimeSec\":" << (unsigned long long)uptimeSec;
  hapOut << ",\"bootTime\":\"" << Utils::escapeJSONString(domusKit.webLog.bootTime).c_str() << "\"";
  hapOut << ",\"resetReason\":\"" << Utils::escapeJSONString(Utils::resetReason()).c_str() << "\"";
  hapOut << ",\"status\":\"" << Utils::escapeJSONString(domusKit.statusString(stat)).c_str() << "\"";
  hapOut << ",\"statusCode\":" << (int)stat;
  hapOut << ",\"statusDurationSec\":" << statTime;
  hapOut << ",\"interface\":\"" << (ethernet?"Ethernet":"WiFi") << "\"";
  hapOut << ",\"ip\":\"" << Utils::escapeJSONString(ipStr.c_str()).c_str() << "\"";
  hapOut << ",\"ipv6\":\"" << Utils::escapeJSONString(ipv6Str.c_str()).c_str() << "\"";
  hapOut << ",\"rssi\":" << rssi;
  hapOut << ",\"bssid\":\"" << Utils::escapeJSONString(bssidStr.c_str()).c_str() << "\"";
  hapOut << ",\"disconnects\":" << (domusKit.connected/2);
  hapOut << ",\"paired\":" << (paired?"true":"false");
  hapOut << ",\"additionalPairing\":" << (additionalPairing?"true":"false");
  hapOut << ",\"adminControllers\":" << adminControllers;
  hapOut << ",\"totalControllers\":" << (int)HAPClient::controllerList.size();
  hapOut << ",\"activeClients\":" << (int)domusKit.hapList.size();
  hapOut << ",\"accessoriesCount\":" << (int)domusKit.Accessories.size();
  hapOut << ",\"configNumber\":" << domusKit.hapConfig.configNumber;
  hapOut << ",\"freeHeapInternal\":" << (int)heap_caps_get_free_size(MALLOC_CAP_DEFAULT|MALLOC_CAP_INTERNAL);
  hapOut << ",\"freeHeapPSRAM\":" << (int)heap_caps_get_free_size(MALLOC_CAP_DEFAULT|MALLOC_CAP_SPIRAM);
  hapOut << ",\"logs\":[";

  if(domusKit.webLog.maxEntries>0){
    int lastIndex=domusKit.webLog.nEntries-domusKit.webLog.maxEntries;
    if(lastIndex<0)
      lastIndex=0;
    boolean first=true;
    for(int i=domusKit.webLog.nEntries-1;i>=lastIndex;i--){
      int index=i%domusKit.webLog.maxEntries;
      if(!first)
        hapOut << ",";
      first=false;
      hapOut << "{\"entry\":" << (i+1)
             << ",\"uptimeSec\":" << (unsigned long long)(domusKit.webLog.log[index].upTime/1000000ULL)
             << ",\"clientIP\":\"" << Utils::escapeJSONString(domusKit.webLog.log[index].clientIP).c_str()
             << "\",\"message\":\"" << Utils::escapeJSONString(domusKit.webLog.log[index].message).c_str() << "\"}";
    }
  }

  hapOut << "]}";
  hapOut.flush();

  if(hapClient){
    hapClient->client.stop();
    delay(1);
    LOG2("------------ SENT! --------------\n");
  }
}
#else
void HAPClient::getStatusURL(HAPClient *, void (*)(const char *, void *), void *, int){
}

void HAPClient::getStatusJSON(HAPClient *, void (*)(const char *, void *), void *){
}
#endif

//////////////////////////////////////

void HAPClient::checkNotifications(){

  if(!domusKit.Notifications.empty()){       // if there are Notifications to process
    eventNotify(domusKit.Notifications);     // transmit EVENT Notifications
    domusKit.Notifications.clear();          // clear Notifications vector
  }
}

//////////////////////////////////////

void HAPClient::checkTimedWrites(){

  unsigned long cTime=millis();                                       // get current time

  auto tw=domusKit.TimedWrites.begin();
  while(tw!=domusKit.TimedWrites.end()){
    if((int32_t)(cTime - tw->second) > 0){                             // timer has expired (wraparound-safe)
       LOG2("Removing PID=%llu  ALARM=%lu\n",tw->first,tw->second);
       tw=domusKit.TimedWrites.erase(tw);
      }
    else
      tw++; 
  }
}

//////////////////////////////////////

void HAPClient::eventNotify(SpanBufVec &pVec, HAPClient *ignore){

  for(auto it=domusKit.hapList.begin(); it!=domusKit.hapList.end(); ++it){          // loop over all connection slots
    if(&(*it)!=ignore){                                                             // if NOT flagged to be ignored (in cases where it is the client making a PUT request)

      domusKit.printfNotify(pVec,&(*it));              // create JSON (which may be of zero length if there are no applicable notifications for this cNum)
      size_t nBytes=hapOut.getSize();
      hapOut.flush();

      if(nBytes>0){                                    // if there ARE notifications to send to client cNum
        
        LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",it->client.remoteIP().toString().c_str());

        hapOut.setLogLevel(2).setHapClient(&(*it));    
        hapOut << "EVENT/1.0 200 OK\r\nContent-Type: application/hap+json\r\nContent-Length: " << nBytes << "\r\n\r\n";
        domusKit.printfNotify(pVec,&(*it));
        hapOut.flush();

        LOG2("\n-------- SENT ENCRYPTED! --------\n");
      }
    }
  }         
}

/////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////////

void HAPClient::tlvRespond(TLV8 &tlv8){

  tlv8.osprint(hapOut);
  size_t nBytes=hapOut.getSize();
  hapOut.flush();
  
  char *body;
  asprintf(&body,"HTTP/1.1 200 OK\r\nContent-Type: application/pairing+tlv8\r\nContent-Length: %d\r\n\r\n",nBytes);      // create Body with Content Length = size of TLV data

  LOG2("\n>>>>>>>>>> %s >>>>>>>>>>\n",client.remoteIP().toString().c_str());
  LOG2(body);
  if(domusKit.getLogLevel()>1)
    tlv8.print();

  hapOut.setHapClient(this);
  hapOut << body;
  tlv8.osprint(hapOut);
  hapOut.flush();

  if(!cPair)
    LOG2("------------ SENT! --------------\n");
  else
    LOG2("-------- SENT ENCRYPTED! --------\n");

  free(body);
  
} // tlvRespond

//////////////////////////////////////

int HAPClient::receiveEncrypted(uint8_t *httpBuf, int messageSize, int offset){

  uint8_t aad[2];
  int nBytes=offset;

  while(client.available()>0){    // stop cleanly when no more frame bytes are currently queued

    if(!readExact(client,aad,2,500)){       // read initial 2-byte AAD record (may be fragmented across TCP packets)
      LOG0("\n\n*** ERROR: Malformed encrypted message frame\n\n");
      return(0);
    }

    int n=aad[0]+aad[1]*256;                // compute number of bytes expected in message after decoding

    if(nBytes+n>messageSize){      // exceeded maximum number of bytes allowed in plaintext message
      LOG0("\n\n*** ERROR:  Decrypted message of %d bytes exceeded maximum expected message length of %d bytes\n\n",nBytes+n,messageSize);
      return(0);
      }

    TempBuffer<uint8_t> tBuf(n+16);      // expected number of total bytes = n bytes in encoded message + 16 bytes for appended authentication tag      

    if(!readExact(client,tBuf,tBuf.len(),500)){
      LOG0("\n\n*** ERROR: Malformed encrypted message frame\n\n");
      return(0);
    }

    if(crypto_aead_chacha20poly1305_ietf_decrypt(httpBuf+nBytes, NULL, NULL, tBuf, tBuf.len(), aad, 2, c2aNonce.get(), c2aKey)==-1){
      LOG0("\n\n*** ERROR: Can't Decrypt Message\n\n");
      return(0);        
    }

    c2aNonce.inc();

    nBytes+=n;          // increment total number of bytes in plaintext message
    
  } // while

  return(nBytes);
    
} // receiveEncrypted

/////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////////

String HAPClient::hex2String(const uint8_t *buf, int n){

  String s="";
  char c[3];

  for(int i=0;i<n;i++){
    sprintf(c,"%02X",buf[i]);
    s+=c;
  }

  return(s);
}

//////////////////////////////////////

String HAPClient::char2String(const uint8_t *buf, int n){

  String s="";

  for(int i=0;i<n;i++)
    s+=(char)buf[i];

  return(s);
}

//////////////////////////////////////

Controller *HAPClient::findController(uint8_t *id){

  for(auto it=controllerList.begin();it!=controllerList.end();it++){
    if(!memcmp((*it).ID,id,hap_controller_IDBYTES))
      return(&*it);
  }

  return(NULL);       // no match
}

//////////////////////////////////////

int HAPClient::nAdminControllers(){

  int n=0;
  for(auto it=controllerList.begin();it!=controllerList.end();it++)
    n+=((*it).admin);
  return(n);
}

//////////////////////////////////////

tagError HAPClient::addController(uint8_t *id, uint8_t *ltpk, boolean admin){

  Controller *cTemp=findController(id);

  tagError err=tagError_None;
  
  if(!cTemp){                                            // new controller    
    if(controllerList.size()<MAX_CONTROLLERS){
      controllerList.emplace_back(id,ltpk,admin);        // create and store data
      LOG2("\n*** Added Controller: %s %s\n\n",char2String(id,hap_controller_IDBYTES).c_str(),admin?"(admin)":"(regular)");
      saveControllers();
    } else {
      LOG0("\n*** ERROR: Can't pair more than %d Controllers\n\n",MAX_CONTROLLERS);
      err=tagError_MaxPeers;
    }    
  } else if(!memcmp(ltpk,cTemp->LTPK,crypto_sign_PUBLICKEYBYTES)){   // existing controller with same LTPK
    LOG2("\n*** Updated Controller: %s from %s to %s\n\n",char2String(id,hap_controller_IDBYTES).c_str(),cTemp->admin?"(admin)":"(regular)",admin?"(admin)":"(regular)");
    cTemp->admin=admin;
    saveControllers();    
  } else {
    LOG0("\n*** ERROR: Invalid request to update the LTPK of an existing Controller\n\n");
    err=tagError_Unknown;    
  }

  return(err);
}          

//////////////////////////////////////

void HAPClient::removeController(uint8_t *id){

  auto it=std::find_if(controllerList.begin(), controllerList.end(), [id](const Controller& cTemp){return(!memcmp(cTemp.ID,id,hap_controller_IDBYTES));});

  if(it==controllerList.end()){
    LOG2("\n*** Request to Remove Controller Ignored - Controller Not Found: %s\n",char2String(id,hap_controller_IDBYTES).c_str());
    return;
  }

  LOG1("\n*** Removing Controller: %s %s\n",char2String((*it).ID,hap_controller_IDBYTES).c_str(),(*it).admin?"(admin)":"(regular)");
  
  tearDown((*it).ID);         // teardown any connections using this Controller
  controllerList.erase(it);   // remove Controller

  if(!nAdminControllers()){   // no more admin Controllers
    
    LOG1("That was last Admin Controller!  Removing any remaining Regular Controllers and unpairing Accessory\n");    
    
    tearDown(NULL);                                              // teardown all remaining connections
    controllerList.clear();                                      // remove all remaining Controllers
    domusKit.updatePairingMDNS();                                // update Status Flag (Table 6-8)
    domusKit.resetStatus();                                      // reset hsStatus and StatusLED
    if(domusKit.pairCallback)                                    // if set, invoke user-defined Pairing Callback to indicate device has been un-paired
      domusKit.pairCallback(false);
  }

  saveControllers();
}

//////////////////////////////////////

void HAPClient::tearDown(uint8_t *id){

  for(HAPClient &hc : domusKit.hapList){
    if(id==NULL || (hc.cPair && !memcmp(id,hc.cPair->ID,hap_controller_IDBYTES))){
      LOG1("*** Terminating Client #%d\n",hc.clientNumber);
      cancelPairSetup(&hc);
      hc.cPair=NULL;
      sodium_memzero(&hc.temp,sizeof(hc.temp));
      sodium_memzero(hc.a2cKey,sizeof(hc.a2cKey));
      sodium_memzero(hc.c2aKey,sizeof(hc.c2aKey));
      hc.client.stop();
    }
  }
}

//////////////////////////////////////

void HAPClient::printControllers(){

  LOG0("Accessory ID:         %s                               LTPK: %s\n",char2String(accessory.ID,17).c_str(),hex2String(accessory.LTPK,32).c_str());

  if(controllerList.empty()){
    LOG0("No Paired Controllers\n");
    return;    
  }
  
  for(auto it=controllerList.begin();it!=controllerList.end();it++)
    LOG0("Paired Controller ID: %s %s  LTPK: %s\n",char2String((*it).ID,hap_controller_IDBYTES).c_str(),(*it).admin?"  (admin)":"(regular)",hex2String((*it).LTPK,crypto_sign_PUBLICKEYBYTES).c_str());
}

//////////////////////////////////////

void HAPClient::saveControllers(){

  if(domusKit.controllerCallback)
    domusKit.controllerCallback();

  if(controllerList.empty()){
    nvs_erase_key(domusKit.hapNVS,"CONTROLLERS");
    nvs_commit(domusKit.hapNVS);
    return;
  }

  TempBuffer<Controller> tBuf(controllerList.size());                    // create temporary buffer to hold Controller data
  std::copy(controllerList.begin(),controllerList.end(),tBuf.get());     // copy data from linked list to buffer
  
  nvs_set_blob(domusKit.hapNVS,"CONTROLLERS",tBuf,tBuf.len());           // update data
  nvs_commit(domusKit.hapNVS);                                           // commit to NVS
}


//////////////////////////////////////
//////////////////////////////////////

Nonce::Nonce(){
  zero();
}

//////////////////////////////////////

void Nonce::zero(){
  n=0;
}

//////////////////////////////////////

const uint8_t *Nonce::get(){
  return(z);
}

//////////////////////////////////////

void Nonce::inc(){
  n++;
}

//////////////////////////////////////
//////////////////////////////////////

HapOut::HapOut(){

  // note - must require all memory allocation to be pulled from INTERNAL heap only

  const uint32_t caps=MALLOC_CAP_DEFAULT | MALLOC_CAP_INTERNAL;

  buffer=(char *)heap_caps_malloc(bufSize+1,caps);                                            // add 1 for adding null terminator when printing text
  encBuf=(uint8_t *)heap_caps_malloc(bufSize+18,caps);                                        // 2-byte AAD + encrypted data + 16-byte authentication tag 
  hash=(uint8_t *)heap_caps_malloc(crypto_hash_sha512_BYTES,caps);                            // space for SHA-512 hash output
  ctx = (crypto_hash_sha512_state *)heap_caps_malloc(sizeof(crypto_hash_sha512_state),caps);  // space for hash context
  
  if(!buffer || !encBuf || !hash || !ctx){
    Serial.printf("\n\n*** FATAL ERROR: Unable to allocate memory for HapOut.  Program Halting.\n\n");
    while(1);
  }

  crypto_hash_sha512_init(ctx);             // initialize context 
}

//////////////////////////////////////

HapOut::~HapOut(){

  flush();
  free(buffer);
  free(encBuf);
  free(hash);
  free(ctx);
}

//////////////////////////////////////

void HapOut::flushBuffer(){
  
  size_t num=pos;

  byteCount+=num;

  buffer[num]='\0';                               // add null terminator but DO NOT increment num (we don't want terminator considered as part of buffer)

  if(callBack)
    callBack(buffer,callBackUserData);

  if(logLevel<=domusKit.getLogLevel()){
    if(enablePrettyPrint)                         // if pretty print needed, use formatted method
      printFormatted(buffer,num,2);
    else                                          // if not, just print
    Serial.print(buffer);         
  }
  
  if(hapClient!=NULL){
    if(!hapClient->cPair){                        // if not encrypted 
      if(!writeAll(hapClient->client,(const uint8_t *)buffer,num)){
        LOG0("\n*** ERROR: Failed to transmit HTTP response; closing client\n\n");
        hapClient->client.stop();
      }
      
    } else {                                      // if encrypted
      
      encBuf[0]=num%256;                          // store number of bytes that encrypts this frame (AAD bytes)
      encBuf[1]=num/256;
      crypto_aead_chacha20poly1305_ietf_encrypt(encBuf+2,NULL,(uint8_t *)buffer,num,encBuf,2,NULL,hapClient->a2cNonce.get(),hapClient->a2cKey);   // encrypt buffer with AAD prepended and authentication tag appended
      
      if(writeAll(hapClient->client,encBuf,num+18)){ // transmit encrypted frame
        hapClient->a2cNonce.inc();                  // increment nonce only after full frame sent
      } else {
        LOG0("\n*** ERROR: Failed to transmit encrypted HAP frame; closing client\n\n");
        hapClient->client.stop();
      }
    }
    delay(1);
  }

  crypto_hash_sha512_update(ctx,(uint8_t *)buffer,num);       // update hash

  pos=0;                                                      // reset buffer
}

//////////////////////////////////////

HapOut& HapOut::flush(){

  flushBuffer();
  
  logLevel=255;
  hapClient=NULL;
  enablePrettyPrint=false;
  inQuotes=false;
  escaped=false;
  byteCount=0;
  indent=0;
  
  if(callBack){
    callBack(NULL,callBackUserData);
    callBack=NULL;
    callBackUserData=NULL;
  }

  crypto_hash_sha512_final(ctx,hash);    // finish SHA-512 and store hash
  crypto_hash_sha512_init(ctx);          // re-initialize context for next time

  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::write(const char *data, size_t len){
  return(write((const uint8_t *)data,len));
}

//////////////////////////////////////

HapOut& HapOut::write(const uint8_t *data, size_t len){

  if(data==NULL)
    return(*this);

  while(len>0){
    if(pos>=bufSize)
      flushBuffer();
    size_t space=bufSize-pos;
    size_t n=(len<space)?len:space;
    memcpy(buffer+pos,data,n);
    pos+=n;
    data+=n;
    len-=n;
    if(pos==bufSize)
      flushBuffer();
  }

  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::put(char c){

  if(pos>=bufSize)
    flushBuffer();

  buffer[pos++]=c;

  if(pos==bufSize)
    flushBuffer();

  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::writeSigned(long long v){
  char numBuf[32];
  int n=snprintf(numBuf,sizeof(numBuf),"%lld",v);
  if(n>0)
    write((const uint8_t *)numBuf,(size_t)n);
  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::writeUnsigned(unsigned long long v){
  char numBuf[32];
  int n=snprintf(numBuf,sizeof(numBuf),"%llu",v);
  if(n>0)
    write((const uint8_t *)numBuf,(size_t)n);
  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::operator<<(const char *s){
  if(s)
    write((const uint8_t *)s,strlen(s));
  return(*this);
}

//////////////////////////////////////

HapOut& HapOut::operator<<(char *s){
  return(*this << (const char *)s);
}

//////////////////////////////////////

HapOut& HapOut::operator<<(char c){
  return(put(c));
}

//////////////////////////////////////

HapOut& HapOut::operator<<(signed char v){
  return(put((char)v));
}

//////////////////////////////////////

HapOut& HapOut::operator<<(unsigned char v){
  return(put((char)v));
}

//////////////////////////////////////

HapOut& HapOut::operator<<(bool v){
  return(put(v?'1':'0'));
}

//////////////////////////////////////

HapOut& HapOut::operator<<(float v){
  return(*this << (double)v);
}

//////////////////////////////////////

HapOut& HapOut::operator<<(double v){
  char numBuf[32];
  int n=snprintf(numBuf,sizeof(numBuf),"%g",v);
  if(n>0)
    write((const uint8_t *)numBuf,(size_t)n);
  return(*this);
}

//////////////////////////////////////

void HapOut::printFormatted(char *buf, size_t nChars, size_t nsp){
  
  for(size_t i=0;i<nChars;i++){
    char c=buf[i];

    if(inQuotes){
      Serial.printf("%c",c);
      if(escaped)
        escaped=false;
      else if(c=='\\')
        escaped=true;
      else if(c=='"')
        inQuotes=false;
      continue;
    }

    if(c=='"'){
      inQuotes=true;
      escaped=false;
      Serial.printf("%c",c);
      continue;
    }

    switch(c){
      
      case '{':
      case '[':
        Serial.printf("%c\n",c);
        indent+=nsp;
        for(size_t j=0;j<indent;j++)
          Serial.printf(" ");
        break;

      case '}':
      case ']':
        Serial.printf("\n");
        if(indent >= nsp)
          indent-=nsp;
        else
          indent=0;
        for(size_t j=0;j<indent;j++)
          Serial.printf(" ");
        Serial.printf("%c",c);
        break;

      case ',':
        Serial.printf("%c\n",c);
        for(size_t j=0;j<indent;j++)
          Serial.printf(" ");
        break;

      default:
        Serial.printf("%c",c);
    }
  }
}

/////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////////

// instantiate all static HAP Client structures and data

pairState HAPClient::pairStatus=pairState_M1;
HAPClient *HAPClient::pairClient=NULL;
unsigned long HAPClient::pairSessionStartMs=0;
uint8_t HAPClient::pairFailCount=0;
unsigned long HAPClient::pairCooldownUntilMs=0;
Accessory HAPClient::accessory;                         
list<Controller, Mallocator<Controller>> HAPClient::controllerList;
 
