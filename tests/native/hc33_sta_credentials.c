/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include "sta_credentials.h"
int main(void)
{
 struct sta_credentials c;
 assert(sta_credentials_parse("HC33_STA 4142 -",&c));assert(c.ssid_len==2&&!strcmp(c.ssid,"AB")&&!c.password[0]);
 assert(sta_credentials_parse("HC33_STA 4142 3132333435363738",&c));assert(!strcmp(c.password,"12345678"));
 const char *bad[]={"", "HC33_STA  -", "HC33_STA 4 -", "HC33_STA 00 -", "HC33_STA 4142 00", "HC33_STA 4142 313233343536373z", "HC33_STA 4142 - extra"};
 for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){assert(!sta_credentials_parse(bad[i],&c));assert(!c.ssid_len&&!c.password[0]);}
 char line[230];strcpy(line,"HC33_STA ");memset(line+9,'4',66);strcpy(line+75," -");assert(!sta_credentials_parse(line,&c));
 strcpy(line,"HC33_STA 41 ");memset(line+12,'4',128);line[140]=0;assert(!sta_credentials_parse(line,&c));
 return 0;
}
