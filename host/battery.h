// Linux power_supply reports percentage and charge status separately.
// A missing or malformed reading must never look like an empty battery.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct battery { int percent, charging; };
static int attribute(const char *root,const char *name,const char *attr,char *buf,size_t size){
    char file[512];
    int n=snprintf(file,sizeof file,"%s/%s/%s",root,name,attr);
    if(n<0 || n>=(int)sizeof file)return 0;
    FILE *f=fopen(file,"r");
    if(!f)return 0;
    int ok=fgets(buf,size,f)!=NULL;
    fclose(f);
    if(ok)buf[strcspn(buf,"\r\n")]=0;
    return ok;
}
static struct battery battery_read(const char *root){
    struct battery b={-1,0};
    DIR *d=opendir(root);
    if(!d)return b;
    struct dirent *entry;
    char val[64];
    while((entry=readdir(d))){
        const char *name=entry->d_name;
        if(*name=='.'||!attribute(root,name,"type",val,sizeof val)||strcmp(val,"Battery"))continue;
        if(!attribute(root,name,"capacity",val,sizeof val))continue;
        if(!val[0] || strlen(val)>3 || strspn(val,"0123456789")!=strlen(val))continue;
        int n=atoi(val);
        if(n>100)continue;
        b.percent=n;
        b.charging=attribute(root,name,"status",val,sizeof val)&&!strcmp(val,"Charging");
        break;
    }
    closedir(d);
    return b;
}
