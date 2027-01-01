/* Tester pages on the computer:  page OUT.565 PAGE.bin [PAGE.bin ...]   draws recorded pages (with the 3-byte header) one over the other; fails on any dot outside. */
#include <stdio.h>
#include <stdlib.h>
#include "tester.h"
static uint16_t lcd[240][320]; static int X1,Y1,X2,Y2,X,Y; static long left;
void lcd_window(int a,int b,int c,int d){ if(left){printf("window not filled: %ld\n",left);exit(1);} if(a<0||b<0||c>319||d>239||a>c||b>d){printf("bad window %d %d %d %d\n",a,b,c,d);exit(1);} X1=X=a;Y1=Y=b;X2=c;Y2=d;left=(long)(c-a+1)*(d-b+1);}
void lcd_dot(unsigned c){ if(left<=0){puts("too many dots");exit(1);} left--; lcd[Y][X]=c; if(++X>X2){X=X1;Y++;} }
void lcd_fill(unsigned c,unsigned n){ while(n--) lcd_dot(c); }
int main(int c,char**v){ static uint8_t b[20000];
 for(int i=2;i<c;i++){ FILE*f=fopen(v[i],"rb"); if(!f){puts(v[i]);return 1;} int n=fread(b,1,20000,f); fclose(f); int r=tester_page(b[0],b+3,n-3); printf("%s code %d: %d objects, battery %d mV\n",v[i],b[0],r,tester_battery(b+3,n-3)); }
 FILE*f=fopen(v[1],"wb"); fwrite(lcd,2,76800,f); fclose(f); return left!=0; }
