/*********************************************************************************
 *  MIT License
 *
 *  Copyright (c) 2026 Rattapon A.
 *
 *  https://github.com/anekhirun/Domus-Kit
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

#include "QrCodeSvg.h"
#include <string.h>

namespace {
// QR Version 1-5, Error Correction Level M (Byte mode data capacity = DATA-2)
const uint8_t DATA_CODEWORDS[5]={16,28,44,64,86};
const uint8_t ECC_PER_BLOCK[5]={10,16,26,18,24};
const uint8_t NUM_BLOCKS[5]={1,1,1,2,2};
const uint8_t ALIGN_CENTER[5]={0,18,22,26,30};

uint8_t gfMul(uint8_t x, uint8_t y){
  uint8_t z=0;
  for(int i=7;i>=0;i--){ z=(uint8_t)((z<<1)^((z>>7)*0x11D)); z^=(uint8_t)(((y>>i)&1)*x); }
  return z;
}

void rsCompute(const uint8_t *data, int len, uint8_t *ecc, int degree){
  uint8_t divisor[30]={0};
  uint8_t rem[30]={0};
  divisor[degree-1]=1;
  uint8_t root=1;
  for(int i=0;i<degree;i++){
    for(int j=0;j<degree;j++){
      divisor[j]=gfMul(divisor[j],root);
      if(j+1<degree) divisor[j]^=divisor[j+1];
    }
    root=gfMul(root,0x02);
  }
  for(int i=0;i<len;i++){
    uint8_t factor=data[i]^rem[0];
    for(int j=0;j<degree-1;j++) rem[j]=rem[j+1];
    rem[degree-1]=0;
    for(int j=0;j<degree;j++) rem[j]^=gfMul(divisor[j],factor);
  }
  memcpy(ecc,rem,(size_t)degree);
}

void putBits(uint8_t *buf, int &bitPos, uint32_t value, int count){
  for(int i=count-1;i>=0;i--){
    if((value>>i)&1u) buf[bitPos>>3]|=(uint8_t)(0x80>>(bitPos&7));
    bitPos++;
  }
}
} // namespace

String QrCodeSvg::generate(const char *text, uint16_t sizePx){
  if(text==NULL) return String("");
  size_t len=strlen(text);
  if(len==0 || len>84) return String("");

  int ver=0;
  for(int v=1;v<=5;v++){
    if(len<=(size_t)(DATA_CODEWORDS[v-1]-2)){ ver=v; break; }
  }
  if(ver==0) return String("");

  int size=17+4*ver;
  int dataLen=DATA_CODEWORDS[ver-1];
  int blocks=NUM_BLOCKS[ver-1];
  int eccLen=ECC_PER_BLOCK[ver-1];
  int blockDataLen=dataLen/blocks;

  // Data codewords: mode 0100 (Byte), 8-bit length, payload, terminator, padding
  uint8_t data[86]={0};
  int bitPos=0;
  putBits(data,bitPos,0x4,4);
  putBits(data,bitPos,(uint32_t)len,8);
  for(size_t i=0;i<len;i++) putBits(data,bitPos,(uint8_t)text[i],8);
  int remaining=dataLen*8-bitPos;
  if(remaining>4) remaining=4;
  bitPos+=remaining;                                    // terminator bits are already zero
  int bytePos=(bitPos+7)/8;
  uint8_t pad=0xEC;
  for(int i=bytePos;i<dataLen;i++){ data[i]=pad; pad=(uint8_t)(pad^0x11^0xEC); }

  // Reed-Solomon ECC per block and block interleaving
  uint8_t ecc[2][30];
  for(int b=0;b<blocks;b++) rsCompute(data+b*blockDataLen,blockDataLen,ecc[b],eccLen);
  uint8_t raw[134];
  int o=0;
  for(int i=0;i<blockDataLen;i++) for(int b=0;b<blocks;b++) raw[o++]=data[b*blockDataLen+i];
  for(int i=0;i<eccLen;i++) for(int b=0;b<blocks;b++) raw[o++]=ecc[b][i];
  int rawBits=o*8;

  // Cells: bit0 = dark module, bit1 = function/reserved (skipped by data placement/mask)
  uint8_t cells[37*37];
  memset(cells,0,sizeof(cells));
  #define QR_SET(X,Y,DARK) do{ cells[(Y)*size+(X)]=(uint8_t)(((DARK)?1:0)|2); }while(0)

  // Finder patterns + separators (top-left, top-right, bottom-left)
  for(int fy=0;fy<2;fy++){
    for(int fx=0;fx<2;fx++){
      if(fx && fy) continue;
      int ox=fx?(size-7):0, oy=fy?(size-7):0;
      for(int dy=-1;dy<=7;dy++){
        for(int dx=-1;dx<=7;dx++){
          int x=ox+dx, y=oy+dy;
          if(x<0 || y<0 || x>=size || y>=size) continue;
          bool dark=(dx>=0 && dx<=6 && dy>=0 && dy<=6) &&
                    (dx==0 || dx==6 || dy==0 || dy==6 || (dx>=2 && dx<=4 && dy>=2 && dy<=4));
          QR_SET(x,y,dark);
        }
      }
    }
  }

  // Timing patterns
  for(int i=8;i<size-8;i++){ QR_SET(i,6,(i&1)==0); QR_SET(6,i,(i&1)==0); }

  // Alignment pattern (versions 2-5 each have one)
  if(ver>=2){
    int c=ALIGN_CENTER[ver-1];
    for(int dy=-2;dy<=2;dy++){
      for(int dx=-2;dx<=2;dx++){
        bool dark=(dx==-2 || dx==2 || dy==-2 || dy==2 || (dx==0 && dy==0));
        QR_SET(c+dx,c+dy,dark);
      }
    }
  }

  // Format info (ECC level M = 0b00, mask 0), BCH(15,5) + XOR 0x5412
  int rem=0;                                            // formatData = (M << 3) | mask0 = 0
  for(int i=0;i<10;i++) rem=(rem<<1)^((rem>>9)*0x537);
  int bits=rem^0x5412;
  for(int i=0;i<=5;i++) QR_SET(8,i,(bits>>i)&1);
  QR_SET(8,7,(bits>>6)&1);
  QR_SET(8,8,(bits>>7)&1);
  QR_SET(7,8,(bits>>8)&1);
  for(int i=9;i<15;i++) QR_SET(14-i,8,(bits>>i)&1);
  for(int i=0;i<8;i++) QR_SET(size-1-i,8,(bits>>i)&1);
  for(int i=8;i<15;i++) QR_SET(8,size-15+i,(bits>>i)&1);
  QR_SET(8,size-8,true);                                // always-dark module

  // Zig-zag data placement + mask pattern 0: (x+y)%2==0
  int bitIdx=0;
  for(int right=size-1;right>=1;right-=2){
    if(right==6) right=5;
    bool upward=((right+1)&2)==0;
    for(int vert=0;vert<size;vert++){
      for(int j=0;j<2;j++){
        int x=right-j;
        int y=upward?(size-1-vert):vert;
        int idx=y*size+x;
        if(cells[idx]&2) continue;
        bool dark=false;
        if(bitIdx<rawBits){ dark=((raw[bitIdx>>3]>>(7-(bitIdx&7)))&1)!=0; bitIdx++; }
        if(((x+y)&1)==0) dark=!dark;
        cells[idx]=(uint8_t)(dark?1:0);
      }
    }
  }
  #undef QR_SET

  if(sizePx==0) sizePx=200;
  int total=size+8;
  String svg;
  svg.reserve((unsigned int)(size*size*3+256));
  svg+="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"";
  svg+=(unsigned int)sizePx;
  svg+="\" height=\"";
  svg+=(unsigned int)sizePx;
  svg+="\" viewBox=\"0 0 ";
  svg+=(unsigned int)total;
  svg+=" ";
  svg+=(unsigned int)total;
  svg+="\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#fff\"/><path d=\"";
  for(int y=0;y<size;y++){
    for(int x=0;x<size;){
      if(cells[y*size+x]&1){
        int x0=x;
        while(x<size && (cells[y*size+x]&1)) x++;
        int w=x-x0;
        svg+='M'; svg+=(unsigned int)(x0+4); svg+=' '; svg+=(unsigned int)(y+4);
        svg+="h"; svg+=(unsigned int)w; svg+="v1h-"; svg+=(unsigned int)w; svg+='z';
      } else {
        x++;
      }
    }
  }
  svg+="\" fill=\"#000\"/></svg>";
  return svg;
}
