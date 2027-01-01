/* kosong: hanya diminta drm.h di luar Linux */
#pragma once
#include <sys/types.h>
#define _IOC(a,b,c,d) ((unsigned long)(((a)<<30)|((d)<<16)|((b)<<8)|(c)))
#define _IO(a,b) _IOC(0,(a),(b),0)
#define _IOR(a,b,t) _IOC(2,(a),(b),sizeof(t))
#define _IOW(a,b,t) _IOC(1,(a),(b),sizeof(t))
#define _IOWR(a,b,t) _IOC(3,(a),(b),sizeof(t))
