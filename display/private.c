// Private fbdev adapter for KOBrowser 0.1.0. Loaded in the browser only.
// Qt owns input and the panel. The child's "framebuffer" is a RAM file.
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

enum { WIDTH=1072, HEIGHT=1448, STRIDE=WIDTH*2 };

static int matches(int fd) {
    char name[64], path[256];
    const char *frame = getenv("FBDEV_DEVICE");
    if (!frame || snprintf(name,sizeof name,"/proc/self/fd/%d",fd)<0) return 0;
    ssize_t n=readlink(name,path,sizeof path);
    return n>0 && n<(ssize_t)sizeof path && (size_t)n==strlen(frame) &&
           memcmp(path,frame,(size_t)n)==0;
}
int frame_ioctl(int,unsigned long,void *) __asm__("ioctl");
int frame_ioctl(int fd,unsigned long cmd,void *arg) {
    if ((cmd!=FBIOGET_FSCREENINFO && cmd!=FBIOGET_VSCREENINFO) || !matches(fd))
        return (int)syscall(SYS_ioctl,fd,cmd,arg);
    if (!arg) { errno=EFAULT; return -1; }
    if (cmd==FBIOGET_FSCREENINFO) {
        struct fb_fix_screeninfo *f=arg;
        memset(f,0,sizeof *f);
        f->line_length=STRIDE;
        f->smem_len=HEIGHT*STRIDE;
        f->visual=FB_VISUAL_TRUECOLOR;
    } else {
        struct fb_var_screeninfo *v=arg;
        memset(v,0,sizeof *v);
        v->xres=v->xres_virtual=WIDTH;
        v->yres=v->yres_virtual=HEIGHT;
        v->bits_per_pixel=16;
        v->red=(struct fb_bitfield){11,5,0};
        v->green=(struct fb_bitfield){5,6,0};
        v->blue=(struct fb_bitfield){0,5,0};
    }
    return 0;
}

static int signal_host(const char *key) {
    const char *path=getenv(key);
    if (!path) return -1;
    int fd=open(path,O_WRONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return -1;
    int ok=write(fd,"1",1)==1;
    close(fd);
    return ok?0:-1;
}

// This version's FbdevDeviceManager discovers every touch device via
// opendir. Never navigate to the panel until this boundary was exercised.
__asm__(".symver dlsym,dlsym@GLIBC_2.4");
DIR *opendir(const char *path) {
    if (!strcmp(path,"/dev/input") || !strcmp(path,"/dev/input/")) {
        signal_host("KOBO_HA_INPUT_BLOCKED");
        errno=EACCES;
        return NULL;
    }
    DIR *(*next)(const char *)=dlsym(RTLD_NEXT,"opendir");
    if (!next) { errno=ENOSYS; return NULL; }
    return next(path);
}

int eink_init(void) { return 0; }
int eink_wait(void) { return 0; }
int eink_refresh(int top,int left,int w,int h,int mode) {
    (void)top; (void)left; (void)mode;
    return w>0 && h>0 ? signal_host("KOBO_HA_FRAME_READY") : -1;
}
