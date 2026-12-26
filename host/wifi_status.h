// Check the reader's local link, not the availability of an external site.
// The Clara uses Linux network interfaces. Some Kobo drivers name Wi-Fi eth0.
#include <sys/stat.h>
static int wifi_connected(const char *routes,const char *devices){
    FILE *f=fopen(routes,"r");
    if(!f)return 0;
    char line[512],name[16],dest[16],mask[16],dir[512],value[32];
    unsigned flags;
    int connected=0;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"%15s %15s %*s %x %*s %*s %*s %15s",name,dest,&flags,mask)!=4 ||
            !(flags&1) || (flags&0x200) || strcmp(dest,"00000000") || strcmp(mask,"00000000") ||
            strchr(name,'/') || name[0]=='.')continue;
        struct stat st;
        int n=snprintf(dir,sizeof dir,"%s/%s/wireless",devices,name);
        if(n<0 || n>=(int)sizeof dir)continue;
        if(strncmp(name,"wlan",4) && strncmp(name,"mlan",4) && strncmp(name,"wifi",4) &&
            strcmp(name,"eth0") && stat(dir,&st)!=0)continue;
        if(attribute(devices,name,"carrier",value,sizeof value) ?
           !strcmp(value,"1") : (attribute(devices,name,"operstate",value,sizeof value) && !strcmp(value,"up"))){
            connected=1;
            break;
        }
    }
    fclose(f);
    return connected;
}
