/* SPDX-License-Identifier: Apache-2.0 */
#ifndef HC33_STA_CREDENTIALS_H
#define HC33_STA_CREDENTIALS_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
struct sta_credentials { char ssid[33]; size_t ssid_len; char password[64]; };
static inline int sta_hex(char c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static inline bool sta_decode(const char *s,size_t n,char *out,size_t cap)
{
    if(n%2 || n/2>=cap)return false;
    for(size_t i=0;i<n;i+=2) {
        int a=sta_hex(s[i]),b=sta_hex(s[i+1]);
        if(a<0||b<0)return false;
        unsigned v=(unsigned)(a*16+b);
        if(v<32||v==127)return false;
        out[i/2]=(char)v;
    }
    out[n/2]=0;return true;
}
/* HC33_STA <SSID hex> <password hex, or '-' for open>. Never logs input. */
static inline bool sta_credentials_parse(const char *line,struct sta_credentials *out)
{
    struct sta_credentials value={0}; bool ok=false;
    if(strncmp(line,"HC33_STA ",9))goto done;
    const char *ssid=line+9,*sep=strchr(ssid,' ');
    if(!sep || sep==ssid)goto done;
    size_t n=(size_t)(sep-ssid);
    if(!sta_decode(ssid,n,value.ssid,sizeof(value.ssid)))goto done;
    value.ssid_len=n/2;
    const char *pass=sep+1;
    if(strcmp(pass,"-")) {
        size_t len=strlen(pass);
        if(len<16 || !sta_decode(pass,len,value.password,sizeof(value.password)))goto done;
    }
    ok=true;
done:
    if(ok)*out=value;else memset(out,0,sizeof(*out));
    memset(&value,0,sizeof(value));return ok;
}
#endif
