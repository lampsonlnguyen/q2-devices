/* Optional USB HID transport. No kernel detachment, USB mode changes, or
 * Bluetooth changes. A USB HID interface must already expose hidraw. */
#include <sys/ioctl.h>
struct q2_hidraw_desc { unsigned size; u8 value[4096]; };
struct q2_hidraw_info { unsigned bustype; short vendor, product; };
#define Q2_HID_SIZE _IOR('H',1,int)
#define Q2_HID_DESC _IOR('H',2,struct q2_hidraw_desc)
#define Q2_HID_INFO _IOR('H',3,struct q2_hidraw_info)
static int usb_keyboard_open(const char *path,struct link *l) {
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return -1;
    struct q2_hidraw_info info={0};
    struct q2_hidraw_desc desc={0};
    int size=0;
    if(ioctl(fd,Q2_HID_INFO,&info)<0 || info.bustype!=3 ||
       ioctl(fd,Q2_HID_SIZE,&size)<0 || size<=0 || size>4096)goto fail;
    desc.size=(unsigned)size;
    if(ioctl(fd,Q2_HID_DESC,&desc)<0 || !desc.size || desc.size>4096)goto fail;
    link_reset(l);
    hid_parse(desc.value,(int)desc.size,&l->hid);
    if(!l->hid.keyboard)goto fail;
    l->kind=KEYBOARD;
    return fd;
fail:
    close(fd);
    return -1;
}
static int usb_keyboard_run(const char *path) {
    int automatic=!strcmp(path,"auto");
    struct out o={0};
    o.keyfd=o.wheelfd=-1;
    struct link l={0};
    link_reset(&l);
    ufd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
    while(!quit){
        int fd=-1;
        if(automatic){
            glob_t paths={0};
            if(!glob("/dev/hidraw*",0,NULL,&paths))
                for(size_t i=0;i<paths.gl_pathc && fd<0;i++)
                    fd=usb_keyboard_open(paths.gl_pathv[i],&l);
            globfree(&paths);
        }else fd=usb_keyboard_open(path,&l);
        if(fd<0){
            if(!automatic){say("USB keyboard interface unavailable");break;}
            for(int i=0;i<10&&!quit;i++)usleep(100000);
            continue;
        }
        say("USB HID keyboard connected");
        while(!quit){
            long now=now_ms();
            keyboard_tick(&o,now);
            int wait=wheel_run(&o,now);
            if(wait<0 || wait>250)wait=250;
            struct pollfd p={fd,POLLIN,0};
            int r=poll(&p,1,wait);
            if(r<0){if(errno==EINTR)continue;break;}
            if(p.revents&(POLLERR|POLLHUP|POLLNVAL))break;
            if(p.revents&POLLIN){
                u8 buf[4096],keys[32];unsigned media;
                ssize_t n=read(fd,buf,sizeof buf);
                if(n<0 && (errno==EAGAIN||errno==EINTR))continue;
                if(n<=0)break;
                if(keyboard_read(&l,buf,(int)n,keys,&media)){
                    if(dry) say("USB keyboard report accepted");
                    else keyboard_output(&o,keys,media,now_ms());
                }
            }
        }
        close(fd);
        link_close(&l,&o,"USB disconnected");
        say("USB HID keyboard disconnected");
        if(!automatic)break;
    }
    if(ufd>=0){close(ufd);ufd=-1;}
    if(o.keyfd>=0)close(o.keyfd);
    if(o.wheelfd>=0)close(o.wheelfd);
    return 0;
}

/* Background USB scanner for the existing service. Only one input device is
 * routed at a time. Never claim interfaces or change USB roles. */
static int usb_auto_fd=-1;
static long usb_auto_at;
static struct link usb_auto_link;
static void usb_auto_stop(struct out *o) {
    if(usb_auto_fd<0)return;
    close(usb_auto_fd);usb_auto_fd=-1;
    link_close(&usb_auto_link,o,"USB disconnected or Bluetooth took priority");
}
static void usb_auto_poll(struct out *o,long now,int bluetooth_active) {
    if(bluetooth_active){usb_auto_stop(o);return;}
    if(usb_auto_fd<0){
        if(now<usb_auto_at)return;
        usb_auto_at=now+1000;
        glob_t paths={0};
        if(!glob("/dev/hidraw*",0,NULL,&paths))
            for(size_t i=0;i<paths.gl_pathc && usb_auto_fd<0;i++)
                usb_auto_fd=usb_keyboard_open(paths.gl_pathv[i],&usb_auto_link);
        globfree(&paths);
        if(usb_auto_fd<0)return;
        say("USB HID keyboard connected");
    }
    for(unsigned i=0;i<16;i++){
        u8 buf[4096],keys[32];unsigned media;
        ssize_t n=read(usb_auto_fd,buf,sizeof buf);
        if(n<0&&(errno==EAGAIN||errno==EINTR))return;
        if(n<=0){usb_auto_stop(o);return;}
        if(keyboard_read(&usb_auto_link,buf,(int)n,keys,&media))
            keyboard_output(o,keys,media,now);
    }
}
