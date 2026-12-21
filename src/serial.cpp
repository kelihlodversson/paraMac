/*
 * Copyright 1989, 1990, 1995, 1997 by Abacus Research and
 * Development, Inc.  All rights reserved.
 */

/*
 * This file is an ugly mess of UNIX specific code portable Mac-side code.
 * The UNIX specific stuff should be put in its appropriate place sometime.
 */

#include <base/common.h>

#include <Serial.h>
#include <DeviceMgr.h>
#include <FileMgr.h>
#include <MemoryMgr.h>
#include <OSUtil.h>

#include <file/file.h>
#include <hfs/hfs.h>
#include <rsys/serial.h>
#include <rsys/device.h>
#include <base/cpu.h>
#include <base/traps.impl.h>
#include <utility>

#include <rsys/unixio.h>

#if !PARAMAC_PTOS
#include <sys/ioctl.h>
#include <termios.h>
#endif

using namespace Executor;

/*
 * TODO:
 *
 * Post events on break action or hardware handshake changes IMII-247
 * Support KillIO from the device manager IMII-248
 * Hardware handshaking on machines that support it IMII-252
 *
 * Finish up the get status routine?
 */

#define AINNAME "\004.AIn"
#define AOUTNAME "\005.AOut"
#define BINNAME "\004.BIn"
#define BOUTNAME "\005.BOut"
#define AINREFNUM (-6)
#define AOUTREFNUM (-7)
#define BINREFNUM (-8)
#define BOUTREFNUM (-9)

#if !defined(XONC)
#define XONC '\21'
#define XOFFC '\23'
#endif

#define SER_START (1)
#define SER_STOP (0)

#if !PARAMAC_PTOS
static OSErr C_ROMlib_serialopen(ParmBlkPtr pbp, DCtlPtr dcp);
REGISTER_FUNCTION_PTR(ROMlib_serialopen, D0(A0,A1));
static OSErr C_ROMlib_serialprime(ParmBlkPtr pbp, DCtlPtr dcp);
REGISTER_FUNCTION_PTR(ROMlib_serialprime, D0(A0,A1));
static OSErr C_ROMlib_serialctl(ParmBlkPtr pbp, DCtlPtr dcp);
REGISTER_FUNCTION_PTR(ROMlib_serialctl, D0(A0,A1));
static OSErr C_ROMlib_serialstatus(ParmBlkPtr pbp, DCtlPtr dcp);
REGISTER_FUNCTION_PTR(ROMlib_serialstatus, D0(A0,A1));
static OSErr C_ROMlib_serialclose(ParmBlkPtr pbp, DCtlPtr dcp);
REGISTER_FUNCTION_PTR(ROMlib_serialclose, D0(A0,A1));
#endif

OSErr Executor::RAMSDOpen(SPortSel port) /* IMII-249 */
{
    OSErr err;
    GUEST<INTEGER> rn;

    switch(port)
    {
        case sPortA:
            if((err = OpenDriver((StringPtr)AINNAME, &rn)) == noErr)
                err = OpenDriver((StringPtr)AOUTNAME, &rn);
            break;
        case sPortB:
            if((err = OpenDriver((StringPtr)BINNAME, &rn)) == noErr)
                err = OpenDriver((StringPtr)BOUTNAME, &rn);
            break;
        default:
            err = openErr;
            break;
    }
    return err;
}

void Executor::RAMSDClose(SPortSel port) /* IMII-250 */
{
    switch(port)
    {
        case sPortA:
            (void)CloseDriver(AINREFNUM);
            (void)CloseDriver(AOUTREFNUM);
            break;
        case sPortB:
            (void)CloseDriver(BINREFNUM);
            (void)CloseDriver(BOUTREFNUM);
            break;
    }
}

OSErr Executor::SerReset(INTEGER rn, INTEGER config) /* IMII-250 */
{
    GUEST<INTEGER> config_s = config;

    return Control(rn, kSERDConfiguration, (Ptr)&config_s);
}

OSErr Executor::SerSetBuf(INTEGER rn, Ptr p, INTEGER len) /* IMII-251 */
{
    sersetbuf_t temp;

    temp.p = p;
    temp.i = len;

    return Control(rn, kSERDInputBuffer, (Ptr)&temp);
}

OSErr Executor::SerHShake(INTEGER rn, const SerShk *flags) /* IMII-251 */
{
    return Control(rn, kSERDSerHShake, (Ptr)flags);
}

OSErr Executor::SerSetBrk(INTEGER rn) /* IMII-252 */
{
    return Control(rn, kSERDSetBreak, (Ptr)0);
}

OSErr Executor::SerClrBrk(INTEGER rn) /* IMII-253 */
{
    return Control(rn, kSERDClearBreak, (Ptr)0);
}

OSErr Executor::SerGetBuf(INTEGER rn, GUEST<LONGINT> *lp) /* IMII-253 */
{
    INTEGER status[11];
    OSErr err;

    if((err = Status(rn, kSERDInputCount, (Ptr)status)) == noErr)
        *lp = *(GUEST<LONGINT> *)status;
    return err;
}

OSErr Executor::SerStatus(INTEGER rn, SerStaRec *serstap) /* IMII-253 */
{
    INTEGER status[11];
    OSErr err;

    if((err = Status(rn, kSERDStatus, (Ptr)status)) == noErr)
        BlockMoveData((Ptr)status, (Ptr)serstap, (Size)sizeof(*serstap));
    return err;
}

#if !PARAMAC_PTOS
#define OPENBIT (1 << 0)

typedef struct
{
    LONGINT fd; /* will be the same for both In and Out */
    struct termios state;
} hidden, *hiddenp;

typedef GUEST<hiddenp> *hiddenh;

static DCtlPtr otherdctl(ParmBlkPtr);
static OSErr serset(LONGINT fd, INTEGER param);
static OSErr serxhshake(LONGINT fd, SerShk *sershkp);
static OSErr setbaud(LONGINT fd, INTEGER baud);
static OSErr flow(LONGINT fd, LONGINT flag);
static OSErr ctlbrk(LONGINT fd, INTEGER flag);

static DCtlPtr otherdctl(ParmBlkPtr pbp)
{
    DCtlHandle h;

    h = 0;
    switch(pbp->cntrlParam.ioCRefNum)
    {
        case AINREFNUM:
            h = GetDCtlEntry(AOUTREFNUM);
            break;
        case AOUTREFNUM:
            h = GetDCtlEntry(AINREFNUM);
            break;
        case BINREFNUM:
            h = GetDCtlEntry(BOUTREFNUM);
            break;
        case BOUTREFNUM:
            h = GetDCtlEntry(BINREFNUM);
            break;
    }
    return h ? *h : 0;
}

/*
 * NOTE:  Currently we're using cufa and cufb; we really should
 *	  delay the opening until we know just what type of flow
 *	  control the user wants to do.
 */
static const char *specialname(ParmBlkPtr pbp)
{
    const char *retval;
    retval = 0;

    switch(pbp->cntrlParam.ioCRefNum)
    {
        case AINREFNUM:
        case AOUTREFNUM:
            retval = "/dev/ttyUSB1";
            break;
        case BINREFNUM:
        case BOUTREFNUM:
            retval = "/dev/ttyUSB2";
            break;
    }
    return retval;
}

typedef void (*compfuncp)(void);

/* callcomp() now lives in device.cpp and is declared in rsys/device.h,
 * so that other native drivers can complete asynchronous calls too. */

#define DOCOMPLETION(pbp, err)                                                \
    (pbp)->ioParam.ioResult = err;                                           \
    if(((pbp)->ioParam.ioTrap & asyncTrpBit) && (pbp)->ioParam.ioCompletion) \
        callcomp(pbp, (pbp)->ioParam.ioCompletion, err);                     \
    return err

#define SERIALDEBUG
#endif

int ROMlib_lasterrnomapped;

OSErr Executor::ROMlib_maperrno() /* INTERNAL */
{
    static constexpr std::pair<int, OSErr> mappings[] = {
        {0, noErr},
        {EPERM, permErr},
        {ENOENT, fnfErr},
        {EIO, ioErr},
        {ENXIO, paramErr},
        {EBADF, fnOpnErr},
        {EAGAIN, fLckdErr},
        {ENOMEM, memFullErr},
        {EACCES, permErr},
        {EFAULT, paramErr},
        {EBUSY, fBsyErr},
        {EEXIST, dupFNErr},
        {EXDEV, fsRnErr},
        {ENODEV, nsvErr},
        {ENOTDIR, dirNFErr},
        {EINVAL, paramErr},
        {ENFILE, tmfoErr},
        {EMFILE, tmfoErr},
        {EFBIG, dskFulErr},
        {ENOSPC, dskFulErr},
        {ESPIPE, posErr},
        {EROFS, wPrErr},
        {EMLINK, dirFulErr},
        {ETXTBSY, fBsyErr},
        {EWOULDBLOCK, permErr},
    };

    const int errno_save = errno;
    ROMlib_lasterrnomapped = errno_save;

    OSErr retval = fsDSIntErr;
    for(auto [hostErr, guestErr] : mappings)
        if(hostErr == errno_save)
            retval = guestErr;

    if(retval == fsDSIntErr)
        warning_unexpected("fsDSIntErr errno = %d", errno_save);

    if(retval == dirNFErr)
        warning_trace_info("dirNFErr errno = %d", errno_save);

    fs_err_hook(retval);
    return retval;
}

#if !PARAMAC_PTOS
static OSErr C_ROMlib_serialopen(ParmBlkPtr pbp, DCtlPtr dcp) /* INTERNAL */
{
    OSErr err;
    DCtlPtr otherp;
    hiddenh h;
    const char *devname;

    err = noErr;
    if(!(dcp->dCtlFlags & OPENBIT))
    {
        h = (hiddenh)NewHandle(sizeof(hidden));
        dcp->dCtlStorage = (Handle)h;
        otherp = otherdctl(pbp);
        if(otherp && (otherp->dCtlFlags & OPENBIT))
        {
            **h = **(hiddenh)otherp->dCtlStorage;
            dcp->dCtlFlags |= OPENBIT;
        }
        else
        {
            err = permErr;
            if((devname = specialname(pbp)))
            {
                err = noErr;
            }
            if(err == noErr)
            {
                (*h)->fd = open(devname, O_RDWR, 0);
                if((*h)->fd < 0)
                    err = ROMlib_maperrno();
                else
                {
                    err = tcgetattr((*h)->fd, &(*h)->state) < 0 ? ROMlib_maperrno() : noErr;
                    dcp->dCtlFlags |= OPENBIT;
                    SerReset(pbp->cntrlParam.ioCRefNum,
                             (pbp->cntrlParam.ioCRefNum == AINREFNUM || pbp->cntrlParam.ioCRefNum == AOUTREFNUM) ? LM(SPPortA) : LM(SPPortB));
                }
            }
        }
    }
#if defined(SERIALDEBUG)
    warning_trace_info("serial open returning %d", (LONGINT)err);
#endif
    DOCOMPLETION(pbp, err);
}

static OSErr C_ROMlib_serialprime(ParmBlkPtr pbp, DCtlPtr dcp) /* INTERNAL */
{
    OSErr err;
    hiddenh h;
    char *buf;
    size_t req_count;

    buf = (char *)pbp->ioParam.ioBuffer;
    req_count = pbp->ioParam.ioReqCount;

    err = noErr;
    if(!(dcp->dCtlFlags & OPENBIT))
        err = notOpenErr;
    else
    {
#if defined(SERIALDEBUG)
        warning_trace_info("serial prime code %d", (LONGINT)(pbp->ioParam.ioTrap & 0xFF));
#endif
        h = (hiddenh)dcp->dCtlStorage;
        switch(pbp->ioParam.ioTrap & 0xFF)
        {
            case aRdCmd:
                if(pbp->cntrlParam.ioCRefNum != AINREFNUM && pbp->cntrlParam.ioCRefNum != BINREFNUM)
                    err = readErr;
                else
                {
/* this may have to be changed since we aren't looking for
		   parity and framing errors */
                    pbp->ioParam.ioActCount = read((*h)->fd, buf, req_count);
#if defined(SERIALDEBUG)
                    warning_trace_info("serial prime read %d bytes, first is 0x%0x",
                                       (LONGINT)pbp->ioParam.ioActCount,
                                       (LONGINT)(unsigned char)buf[0]);
#endif
                }
                break;
            case aWrCmd:
                if(pbp->cntrlParam.ioCRefNum != AOUTREFNUM && pbp->cntrlParam.ioCRefNum != BOUTREFNUM)
                    err = writErr;
                else
                {
#if defined(SERIALDEBUG)
                    warning_trace_info("serial prime writing %d bytes, first is 0x%0x",
                                       (LONGINT)req_count,
                                       (LONGINT)(unsigned char)buf[0]);
#endif
                    pbp->ioParam.ioActCount = write((*h)->fd,
                                                       buf, req_count);
                }
                break;
            default:
                err = badUnitErr;
                break;
        }
    }
#if defined(SERIALDEBUG)
    warning_trace_info("serial prime returning %d", (LONGINT)err);
#endif
    DOCOMPLETION(pbp, err);
}

static OSErr serset(LONGINT fd, INTEGER param)
{
    struct termios settings;

    OSErr err;
    LONGINT baud, csize, stopbits, parity;

#if !defined(LETGCCWAIL)
    baud = 0;
    csize = 0;
    stopbits = 0;
#endif

    err = noErr;

    switch(param & 0x3FF)
    {
        case baud300:
            baud = B300;
            break;
        case baud600:
            baud = B600;
            break;
        case baud1200:
            baud = B1200;
            break;
        case baud1800:
            baud = B1800;
            break;
        case baud2400:
            baud = B2400;
            break;
        case baud4800:
            baud = B4800;
            break;
        case baud9600:
            baud = B9600;
            break;
        case baud19200:
            baud = B19200;
            break;
        case 1: /* really 38400 according to Terminal 2.2 source */
            baud = B38400;
            break;
        case baud3600: /* these case labels aren't necessary since they */
        case baud7200: /* fall into default anyway, just thought you */
        case baud57600: /* might like to know what you're missing */
        default:
/*
 * NOTE: setting controlErr here isn't probably a good idea, since
 *       Compuserve Signup does a serset with baud57600 and then later
 *	 adjusts the baud with a "setbaud"
 */
#if 0
	err = controlErr;
#else
            baud = B2400;
#endif
            break;
    }

    switch(param & 0xC00)
    {

        case data5:
        case data6:
            err = controlErr;
            break;

        case data7:
            csize = CS7;
            break;

        case data8:
            csize = CS8;
            break;
    }

    switch(param & 0x3000)
    {

        case oddParity:
            parity = (PARENB | PARODD);
            break;

        case evenParity:
            parity = PARENB;
            break;

        default:
            parity = 0;
            break;
    }

    switch((param >> 14) & 0x3)
    {
        case 1:
            stopbits = 0;
            break;
        case 3:
            stopbits = CSTOPB;
            break;
        case 0:
        case 2:
            err = controlErr;
            break;
    }

    if(err == noErr)
    {
        /* Build the line settings from scratch.  Zero first: the old
         * System V version left c_cc[] uninitialized, which meant VMIN
         * and VTIME were garbage.  VMIN = VTIME = 0 gives a polling
         * read(), which is what the Prime routine wants -- it checks
         * FIONREAD before reading. */
        memset(&settings, 0, sizeof settings);
        settings.c_iflag = IGNPAR | IXON | IXOFF;
        settings.c_oflag = 0;
        /* CREAD was missing here; without it the receiver stays off and
         * no input ever arrives.  CLOCAL keeps us from blocking on
         * modem control lines we don't emulate. */
        settings.c_cflag = csize | stopbits | parity | CREAD | CLOCAL;
        settings.c_lflag = 0;
        settings.c_cc[VMIN] = 0;
        settings.c_cc[VTIME] = 0;
        if(cfsetispeed(&settings, baud) < 0 || cfsetospeed(&settings, baud) < 0)
            err = ROMlib_maperrno();
        else
            err = tcsetattr(fd, TCSADRAIN, &settings) < 0 ? ROMlib_maperrno() : noErr;
    }
    return err;
}

static OSErr serxhshake(LONGINT fd, SerShk *sershkp)
{
    struct termios settings;
    OSErr err;

    err = noErr;
    if(tcgetattr(fd, &settings) < 0)
        err = ROMlib_maperrno();
    else
    {
        if(sershkp->fXOn)
        {
            settings.c_iflag |= IXON;
        }
        else
            settings.c_iflag &= ~IXON;
        if(sershkp->fInX)
        {
            settings.c_iflag |= IXOFF;
        }
        else
            settings.c_iflag &= ~IXOFF;
        err = tcsetattr(fd, TCSADRAIN, &settings) < 0 ? ROMlib_maperrno() : noErr;
    }
    return err;
}

static OSErr setbaud(LONGINT fd, INTEGER baud)
{
    struct termios settings;
    static INTEGER rates[] = {
        50, 75, 110, 134, 150, 200, 300,
        600, 1200, 1800, 2400, 4800, 9600, 19200,
        (INTEGER)38400, (INTEGER)32767,
    },
                   *ip;
    /* Parallel to rates[], minus the 32767 sentinel.  The old code
     * relied on the B* constants being numerically equal to the index
     * plus one, which is true on Linux but is not portable. */
    static const speed_t speeds[] = {
        B50, B75, B110, B134, B150, B200, B300,
        B600, B1200, B1800, B2400, B4800, B9600, B19200,
        B38400,
    };
    OSErr err;

    for(ip = rates; *ip < baud; ip++)
        ;
    /* ip != rates guards the ip[-1] read below; the original walked off
     * the front of the array for any requested rate <= 50. */
    if(*ip == 32767 || (ip != rates && ip[0] - baud > baud - ip[-1]))
        --ip;
    if(tcgetattr(fd, &settings) < 0)
        err = ROMlib_maperrno();
    else
    {
        speed_t speed = speeds[ip - rates];

        if(cfsetispeed(&settings, speed) < 0 || cfsetospeed(&settings, speed) < 0)
            err = ROMlib_maperrno();
        else
            err = tcsetattr(fd, TCSADRAIN, &settings) < 0 ? ROMlib_maperrno() : noErr;
    }
    return err;
}

static OSErr ctlbrk(LONGINT fd, INTEGER flag)
{
    OSErr err;

    if(flag == SER_START)
    {
        /* NOTE:  This will send a break for 1/4 sec */
        err = tcsendbreak(fd, 0);
    }
    else
        err = noErr;
    return err < 0 ? ROMlib_maperrno() : noErr;
}

static OSErr flow(LONGINT fd, LONGINT flag)
{
    OSErr err;

    /* TCXONC's 0/1 arguments were TCOOFF/TCOON. */
    err = tcflow(fd, flag == SER_STOP ? TCOOFF : TCOON);
    return err < 0 ? ROMlib_maperrno() : noErr;
}

#define SERKILLIO 1

static OSErr C_ROMlib_serialctl(ParmBlkPtr pbp, DCtlPtr dcp) /* INTERNAL */
{
    OSErr err;
    hiddenh h;

    if(!(dcp->dCtlFlags & OPENBIT))
        err = notOpenErr;
    else
    {
#if defined(SERIALDEBUG)
        warning_trace_info("serial control code = %d, param0 = 0x%x",
                           (LONGINT)pbp->cntrlParam.csCode,
                           (LONGINT)(unsigned short)pbp->cntrlParam.csParam[0]);
#endif
        h = (hiddenh)dcp->dCtlStorage;
        switch(pbp->cntrlParam.csCode)
        {
            case SERKILLIO:
                err = noErr; /* All I/O done synchronously */
                break;
            case kSERDConfiguration:
                err = serset((*h)->fd, pbp->cntrlParam.csParam[0]);
                break;
            case kSERDInputBuffer:
                err = noErr; /* ignored */
                break;
            case kSERDSerHShake:
            case kSERDHandshake: /* NOTE:  DTR handshake isn't supported  */
                err = serxhshake((*h)->fd, (SerShk *)pbp->cntrlParam.csParam);
                break;
            case kSERDSetBreak:
                err = ctlbrk((*h)->fd, SER_START);
                break;
            case kSERDClearBreak:
                err = ctlbrk((*h)->fd, SER_STOP);
                break;
            case kSERDBaudRate:
                err = setbaud((*h)->fd, pbp->cntrlParam.csParam[0]);
                break;
            case kSERDMiscOptions:
                err = controlErr; /* not supported */
                break;
            case kSERDAssertDTR:
                err = controlErr; /* not supported */
                break;
            case kSERDNegateDTR:
                err = controlErr; /* not supported */
                break;
            case kSERDSetPEChar:
                err = controlErr; /* not supported */
                break;
            case kSERDSetPEAltChar:
                err = controlErr; /* not supported */
                break;
            case kSERDSetXOffFlag:
                err = flow((*h)->fd, SER_STOP);
                break;
            case kSERDClearXOffFlag:
                err = flow((*h)->fd, SER_START);
                break;
            case kSERDSendXOn:
                err = controlErr; /* not supported */
                break;
            case kSERDSendXOnOut:
            {
                char c = XONC;
                err = write((*h)->fd, &c, 1) != 1 ? ROMlib_maperrno() : noErr;
                break;
            }
            case kSERDSendXOff:
                err = controlErr; /* not supported */
                break;
            case kSERDSendXOffOut:
            {
                char c = XOFFC;
                err = write((*h)->fd, &c, 1) != 1 ? ROMlib_maperrno() : noErr;
                break;
            }
            case kSERDResetChannel:
                err = controlErr; /* not supported */
                break;
            default:
                err = controlErr;
                break;
        }
    }
#if defined(SERIALDEBUG)
    warning_trace_info("serial control returning %d", (LONGINT)err);
#endif
    DOCOMPLETION(pbp, err);
}

/*
 * NOTE:  kSERDStatus lies about everything except rdPend.
 */

static OSErr C_ROMlib_serialstatus(ParmBlkPtr pbp, DCtlPtr dcp) /* INTERNAL */
{
    OSErr err;
    hiddenh h;
    LONGINT n;

    if(!(dcp->dCtlFlags & OPENBIT))
        err = notOpenErr;
    else
    {
#if defined(SERIALDEBUG)
        warning_trace_info("serial status csCode = %d", (LONGINT)pbp->cntrlParam.csCode);
#endif
        h = (hiddenh)dcp->dCtlStorage;
        switch(pbp->cntrlParam.csCode)
        {
            case kSERDInputCount:
                if(ioctl((*h)->fd, FIONREAD, &n) < 0)
                    err = ROMlib_maperrno();
                else
                {
#if defined(SERIALDEBUG)
                    warning_trace_info("serial status getbuf = %d", (LONGINT)n);
#endif
                    *(GUEST<LONGINT> *)pbp->cntrlParam.csParam = n;
                    err = noErr;
                }
                break;
            case kSERDStatus:
                if(ioctl((*h)->fd, FIONREAD, &n) < 0)
                    err = ROMlib_maperrno();
                else
                {
                    ((SerStaRec *)pbp->cntrlParam.csParam)->cumErrs = 0;
                    ((SerStaRec *)pbp->cntrlParam.csParam)->xOffSent = 0;
                    ((SerStaRec *)pbp->cntrlParam.csParam)->rdPend = n > 0 ? 1 : 0;
                    ((SerStaRec *)pbp->cntrlParam.csParam)->wrPend = 0;
                    ((SerStaRec *)pbp->cntrlParam.csParam)->ctsHold = 0;
                    ((SerStaRec *)pbp->cntrlParam.csParam)->xOffHold = 0;
                    err = noErr;
                }
                break;
            default:
                err = statusErr;
                break;
        }
    }
#if defined(SERIALDEBUG)
    warning_trace_info("serial status returning %d", (LONGINT)err);
#endif
    DOCOMPLETION(pbp, err);
}

static void restorecloseanddispose(hiddenh h)
{
    tcsetattr((*h)->fd, TCSADRAIN, &(*h)->state);
    close((*h)->fd);
    DisposeHandle((Handle)h);
}

static OSErr C_ROMlib_serialclose(ParmBlkPtr pbp, DCtlPtr dcp) /* INTERNAL */
{
    OSErr err;
    hiddenh h;

    if(dcp->dCtlFlags & OPENBIT)
    {
        h = (hiddenh)dcp->dCtlStorage;
        restorecloseanddispose(h);
        dcp->dCtlFlags &= ~OPENBIT;
        err = noErr;
    }
    else
        err = notOpenErr;
#if defined(SERIALDEBUG)
    warning_trace_info("serial close returning %d", (LONGINT)err);
#endif
    DOCOMPLETION(pbp, err);
}

void Executor::InitSerialDriver()
{
    RegisterDriver({
            &ROMlib_serialopen, &ROMlib_serialprime, &ROMlib_serialctl,
            &ROMlib_serialstatus, &ROMlib_serialclose, (StringPtr) "\04.AIn", -6,
        });

     RegisterDriver({
            &ROMlib_serialopen, &ROMlib_serialprime, &ROMlib_serialctl,
            &ROMlib_serialstatus, &ROMlib_serialclose, (StringPtr) "\05.AOut", -7,
        });

    RegisterDriver({
            &ROMlib_serialopen, &ROMlib_serialprime, &ROMlib_serialctl,
            &ROMlib_serialstatus, &ROMlib_serialclose, (StringPtr) "\04.BIn", -8,
        });

    RegisterDriver({
            &ROMlib_serialopen, &ROMlib_serialprime, &ROMlib_serialctl,
            &ROMlib_serialstatus, &ROMlib_serialclose, (StringPtr) "\05.BOut", -9,
        });
}
#else
void Executor::InitSerialDriver()
{
    // The headless target has no host serial device mapping.
}
#endif
