/* Linux uinput backend, included by devices.c. Use the legacy setup ABI
 * supported by older kernels; native timeval for host/target event layout. */
#include <sys/ioctl.h>
#include <sys/time.h>
struct q2_ui_setup {
    char name[80];
    u16 bustype, vendor, product, version;
    unsigned ff_effects_max;
    int absmax[64], absmin[64], absfuzz[64], absflat[64];
};
struct q2_ui_event { struct timeval time; u16 type, code; int value; };
#define Q2_UI_CREATE _IO('U',1)
#define Q2_UI_DESTROY _IO('U',2)
#define Q2_UI_EVBIT _IOW('U',100,int)
#define Q2_UI_KEYBIT _IOW('U',101,int)
static int keyboard_virtual_enabled;
static int keyboard_virtual_fd=-1;
static u8 keyboard_virtual_held[32];
/* USB HID usage page 7 -> Linux evdev codes. Zero = unsupported.
 * Consumer media remains on the existing Q2 control path. */
static unsigned keyboard_linux_code(unsigned u) {
    static const u16 map[256] = {
        [4]=30,[5]=48,[6]=46,[7]=32,[8]=18,[9]=33,[10]=34,[11]=35,
        [12]=23,[13]=36,[14]=37,[15]=38,[16]=50,[17]=49,[18]=24,[19]=25,
        [20]=16,[21]=19,[22]=31,[23]=20,[24]=22,[25]=47,[26]=17,[27]=45,[28]=21,[29]=44,
        [30]=2,[31]=3,[32]=4,[33]=5,[34]=6,[35]=7,[36]=8,[37]=9,[38]=10,[39]=11,
        [40]=28,[41]=1,[42]=14,[43]=15,[44]=57,[45]=12,[46]=13,[47]=26,[48]=27,
        [49]=43,[50]=86,[51]=39,[52]=40,[53]=41,[54]=51,[55]=52,[56]=53,[57]=58,
        [58]=59,[59]=60,[60]=61,[61]=62,[62]=63,[63]=64,[64]=65,[65]=66,[66]=67,[67]=68,
        [68]=87,[69]=88,[70]=99,[71]=70,[72]=119,[73]=110,[74]=102,[75]=104,
        [76]=111,[77]=107,[78]=109,[79]=106,[80]=105,[81]=108,[82]=103,
        [83]=69,[84]=98,[85]=55,[86]=74,[87]=78,[88]=96,[89]=79,[90]=80,
        [91]=81,[92]=75,[93]=76,[94]=77,[95]=71,[96]=72,[97]=73,[98]=82,[99]=83,
        [100]=86,[101]=127,[103]=117,
        [224]=29,[225]=42,[226]=56,[227]=125,[228]=97,[229]=54,[230]=100,[231]=126
    };
    return u<256?map[u]:0;
}
static void keyboard_virtual_close(void) {
    if(keyboard_virtual_fd>=0){
        ioctl(keyboard_virtual_fd,Q2_UI_DESTROY);
        close(keyboard_virtual_fd);
        keyboard_virtual_fd=-1;
    }
    memset(keyboard_virtual_held,0,sizeof keyboard_virtual_held);
}
static int keyboard_virtual_open(void) {
    if(keyboard_virtual_fd>=0)return 1;
    if(!keyboard_virtual_enabled||dry)return 0;
    static const char *const paths[]={"/dev/uinput","/dev/input/uinput","/dev/misc/uinput"};
    int fd=-1;
    for(unsigned i=0;i<sizeof paths/sizeof paths[0] && fd<0;i++)
        fd=open(paths[i],O_WRONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return 0;
    if(ioctl(fd,Q2_UI_EVBIT,EV_KEY)<0 || ioctl(fd,Q2_UI_EVBIT,20)<0)goto fail;
    for(unsigned u=0;u<256;u++){
        unsigned code=keyboard_linux_code(u);
        if(code && ioctl(fd,Q2_UI_KEYBIT,code)<0)goto fail;
    }
    struct q2_ui_setup dev={0};
    memcpy(dev.name,"Q2 Bluetooth Keyboard",sizeof "Q2 Bluetooth Keyboard");
    dev.bustype=0x05;dev.version=1;
    if(write(fd,&dev,sizeof dev)!=(ssize_t)sizeof dev || ioctl(fd,Q2_UI_CREATE)<0)goto fail;
    keyboard_virtual_fd=fd;
    say("virtual Linux keyboard created");
    return 1;
fail:
    close(fd);
    return 0;
}
/* Send modifiers before ordinary presses, and ordinary releases before
 * modifier releases. Compare Linux codes (some usages alias one code). */
static int keyboard_virtual_apply(const u8 keys[32]) {
    if(keyboard_virtual_fd<0)return 0;
    unsigned char old[256]={0},next[256]={0};
    struct q2_ui_event events[257];
    unsigned n=0;
    for(unsigned u=0;u<256;u++){
        unsigned c=keyboard_linux_code(u);
        if(c){old[c]|=!!(keyboard_virtual_held[u/8]&(1u<<(u%8)));
              next[c]|=!!(keys[u/8]&(1u<<(u%8)));}
    }
    for(unsigned pass=0;pass<4;pass++)
        for(unsigned c=1;c<256;c++){
            int mod=c==29||c==42||c==54||c==56||c==97||c==100||c==125||c==126;
            if(old[c]==next[c] || pass!=(unsigned)(next[c]?(mod?2:3):(mod?1:0)))continue;
            events[n++]=(struct q2_ui_event){{0,0},EV_KEY,(u16)c,next[c]};
        }
    if(n){
        events[n++]=(struct q2_ui_event){{0,0},EV_SYN,0,0};
        size_t bytes=n*sizeof events[0];
        if(write(keyboard_virtual_fd,events,bytes)!=(ssize_t)bytes){
            keyboard_virtual_close();
            say("virtual keyboard write failed; reverting to Q2 controls");
            return 0;
        }
    }
    memcpy(keyboard_virtual_held,keys,32);
    return 1;
}
